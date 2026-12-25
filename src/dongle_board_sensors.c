#include <nrfx_pdm.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/pinctrl.h>
#include <zephyr/irq.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/byteorder.h>

#include "dongle_board_sensors.h"

#define MIC_NODE DT_NODELABEL(pdm0)
/* 1.28 MHz / 80 = 16 kHz, so one block is 20 ms. */
#define MIC_BLOCK_SAMPLES 320
#define SENSOR_RETRY_MS 1000

#define LSM_WHO_AM_I 0x0f
#define LSM_ACCEL_CTRL 0x10
#define LSM_GYRO_CTRL 0x11
#define LSM_INTERFACE_CTRL 0x12
#define LSM_GYRO_OUT 0x22

#define QMI_WHO_AM_I 0x00
#define QMI_INTERFACE_CTRL 0x02
#define QMI_ACCEL_CTRL 0x03
#define QMI_GYRO_CTRL 0x04
#define QMI_SENSOR_ENABLE 0x08
#define QMI_ACCEL_OUT 0x35

enum motion_chip { MOTION_NONE, MOTION_LSM6, MOTION_QMI8658 };

static const struct device *const motion_bus = DEVICE_DT_GET(DT_NODELABEL(xiao_i2c));
static uint8_t motion_addr;
static enum motion_chip imu;
static int64_t motion_retry_at;
static int64_t motion_ready_at;
static bool mic_configured;
static bool mic_running;
static int64_t mic_retry_at;
static int64_t mic_last_read;
static uint16_t mic_peak;
static uint8_t mic_level;
static bool mic_valid;

/*
 * Zephyr 4.1's DMIC driver queues the buffer it has just handed to the PDM instead of the one that
 * was filled, so use nrfx directly. Each block is reduced to these totals in the interrupt handler.
 */
struct mic_totals {
    uint32_t samples;
    int64_t sum;
    uint64_t square_sum;
    int16_t min;
    int16_t max;
};

PINCTRL_DT_DEFINE(MIC_NODE);
static const nrfx_pdm_t mic = NRFX_PDM_INSTANCE(0);
static int16_t mic_buffers[2][MIC_BLOCK_SAMPLES] __aligned(4);
static uint8_t mic_first_buffers;
static struct mic_totals mic_totals;

static bool motion_write(uint8_t addr, uint8_t reg, uint8_t value) {
    return i2c_reg_write_byte(motion_bus, addr, reg, value) == 0;
}

static void probe_motion(int64_t now) {
    static const uint8_t addresses[] = {0x6a, 0x6b};
    motion_retry_at = now + SENSOR_RETRY_MS;
    if (!device_is_ready(motion_bus)) {
        return;
    }

    for (size_t i = 0; i < ARRAY_SIZE(addresses); i++) {
        uint8_t addr = addresses[i];
        uint8_t id;
        if (!i2c_reg_read_byte(motion_bus, addr, LSM_WHO_AM_I, &id) &&
            (id == 0x69 || id == 0x6a || id == 0x6c)) {
            /* Block data update, address increment, 52 Hz, ±2 g and ±250 dps. */
            if (!motion_write(addr, LSM_INTERFACE_CTRL, 0x44) ||
                !motion_write(addr, LSM_ACCEL_CTRL, 0x30) ||
                !motion_write(addr, LSM_GYRO_CTRL, 0x30)) {
                motion_write(addr, LSM_ACCEL_CTRL, 0);
                motion_write(addr, LSM_GYRO_CTRL, 0);
                continue;
            }
            imu = MOTION_LSM6;
        } else if (!i2c_reg_read_byte(motion_bus, addr, QMI_WHO_AM_I, &id) && id == 0x05) {
            /* Auto-increment with little-endian output, ±2 g and ±256 dps. */
            if (!motion_write(addr, QMI_SENSOR_ENABLE, 0) ||
                !motion_write(addr, QMI_INTERFACE_CTRL, 0x40) ||
                !motion_write(addr, QMI_ACCEL_CTRL, 0x06) ||
                !motion_write(addr, QMI_GYRO_CTRL, 0x46) ||
                !motion_write(addr, QMI_SENSOR_ENABLE, 0x03)) {
                continue;
            }
            imu = MOTION_QMI8658;
        } else {
            continue;
        }
        motion_addr = addr;
        motion_ready_at = now + 250;
        break;
    }
}

static void stop_motion(void) {
    if (imu == MOTION_LSM6) {
        motion_write(motion_addr, LSM_ACCEL_CTRL, 0);
        motion_write(motion_addr, LSM_GYRO_CTRL, 0);
    } else if (imu == MOTION_QMI8658) {
        motion_write(motion_addr, QMI_SENSOR_ENABLE, 0);
    }
    imu = MOTION_NONE;
}

static void read_motion(struct dongle_board_readings *readings, int64_t now) {
    if (imu == MOTION_NONE && now >= motion_retry_at) {
        probe_motion(now);
    }
    if (imu == MOTION_NONE || now < motion_ready_at) {
        return;
    }

    bool lsm = imu == MOTION_LSM6;
    uint8_t bytes[12];
    if (i2c_burst_read(motion_bus, motion_addr, lsm ? LSM_GYRO_OUT : QMI_ACCEL_OUT, bytes,
                       sizeof(bytes))) {
        stop_motion();
        motion_retry_at = now + SENSOR_RETRY_MS;
        return;
    }

    const uint8_t *accel = bytes + (lsm ? 6 : 0);
    const uint8_t *gyro = bytes + (lsm ? 0 : 6);
    for (size_t axis = 0; axis < 3; axis++) {
        int32_t a = (int16_t)sys_get_le16(accel + 2 * axis);
        int32_t g = (int16_t)sys_get_le16(gyro + 2 * axis);
        readings->acceleration_mg[axis] = lsm ? a * 61 / 1000 : a * 1000 / 16384;
        readings->angular_rate_dps[axis] = lsm ? g * 875 / 100000 : g / 128;
    }
    readings->motion_valid = true;
}

static void mic_event(const nrfx_pdm_evt_t *event) {
    /* Stopping also releases buffers, but those are incomplete and request no replacement. */
    if (!event->buffer_requested) {
        return;
    }

    int16_t *buffer = event->buffer_released;
    if (buffer) {
        for (size_t i = 0; i < MIC_BLOCK_SAMPLES; i++) {
            int32_t sample = buffer[i];
            mic_totals.sum += sample;
            mic_totals.square_sum += (uint32_t)(sample * sample);
            mic_totals.min = MIN(mic_totals.min, sample);
            mic_totals.max = MAX(mic_totals.max, sample);
        }
        mic_totals.samples += MIC_BLOCK_SAMPLES;
    } else if (mic_first_buffers < ARRAY_SIZE(mic_buffers)) {
        buffer = mic_buffers[mic_first_buffers++];
    } else {
        return;
    }
    nrfx_pdm_buffer_set(&mic, buffer, MIC_BLOCK_SAMPLES);
}

static struct mic_totals take_mic_totals(void) {
    unsigned int key = irq_lock();
    struct mic_totals totals = mic_totals;
    mic_totals = (struct mic_totals){.min = INT16_MAX, .max = INT16_MIN};
    irq_unlock(key);
    return totals;
}

static bool configure_mic(void) {
    if (pinctrl_apply_state(PINCTRL_DT_DEV_CONFIG_GET(MIC_NODE), PINCTRL_STATE_DEFAULT) < 0) {
        return false;
    }
    IRQ_CONNECT(DT_IRQN(MIC_NODE), DT_IRQ(MIC_NODE, priority), nrfx_isr, nrfx_pdm_0_irq_handler, 0);

    nrfx_pdm_config_t config = NRFX_PDM_DEFAULT_CONFIG(0, 0);
    config.skip_gpio_cfg = true;
    config.skip_psel_cfg = true;
    config.clock_freq = NRF_PDM_FREQ_1280K;
    config.ratio = NRF_PDM_RATIO_80X;
    config.interrupt_priority = DT_IRQ(MIC_NODE, priority);
    return nrfx_pdm_init(&mic, &config, mic_event) == NRFX_SUCCESS;
}

static void start_mic(int64_t now) {
    mic_retry_at = now + SENSOR_RETRY_MS;
    if (!mic_configured) {
        mic_configured = configure_mic();
    }
    if (mic_configured) {
        take_mic_totals();
        mic_first_buffers = 0;
        mic_running = nrfx_pdm_start(&mic) == NRFX_SUCCESS;
        mic_last_read = now;
    }
}

static void stop_mic(void) {
    if (mic_running) {
        nrfx_pdm_stop(&mic);
        mic_running = false;
    }
    mic_valid = false;
    mic_level = 0;
}

static void read_mic(struct dongle_board_readings *readings, int64_t now) {
    if (!mic_running && now >= mic_retry_at) {
        start_mic(now);
    }
    if (!mic_running) {
        return;
    }

    struct mic_totals totals = take_mic_totals();
    if (totals.samples) {
        /* A PDM microphone has a DC offset. Measure only the sound around it. */
        int32_t mean = totals.sum / (int32_t)totals.samples;
        uint32_t mean_square = totals.square_sum / totals.samples - (int64_t)mean * mean;
        uint8_t level = 0;
        for (uint32_t threshold = 16; level < DONGLE_MIC_STEPS &&
                                      mean_square >= threshold * threshold; threshold *= 2) {
            level++;
        }
        mic_level = MAX(level, mic_level ? mic_level - 1 : 0);
        mic_peak = MAX(totals.max - mean, mean - totals.min);
        mic_valid = true;
        mic_last_read = now;
    } else if (now - mic_last_read > 500) {
        stop_mic();
    }
    readings->mic_valid = mic_valid;
    readings->mic_peak = mic_peak;
    readings->mic_level = mic_level;
}

void dongle_board_sensors_read(struct dongle_board_readings *readings) {
    int64_t now = k_uptime_get();
    *readings = (struct dongle_board_readings){0};
    read_motion(readings, now);
    read_mic(readings, now);
}

void dongle_board_sensors_stop(void) {
    stop_mic();
    stop_motion();
    mic_retry_at = 0;
    motion_retry_at = 0;
}
