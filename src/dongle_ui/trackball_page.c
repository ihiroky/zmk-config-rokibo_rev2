#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include <zmk/keymap.h>
#include <zmk/pointing/input_processor_runtime.h>
#include <zmk/pointing/trackball_scroll.h>

#include "../display_sensor_settings.h"
#include "motion.h"
#include "pages.h"
#include "../ips/metrics.h"
#include "../ips/split_link.h"
#include "../ips/widgets.h"

#define SENSOR_REFRESH_MS 2000
#define SENSOR_EXPIRY_MS 4000

#define MOUSE_PROCESSOR DEVICE_DT_GET(DT_NODELABEL(mouse_runtime_input_processor))
#define SCROLL_PROCESSOR DEVICE_DT_GET(DT_NODELABEL(scroll_runtime_input_processor))

/* The right half's latest answer. A CPI of zero means that there is none. */
static struct display_sensor_settings sensor;

static void refresh_sensor(bool opened) {
    static uint32_t request_id;
    static int64_t next_request;
    static int64_t received_at;

    int64_t now = k_uptime_get();
    uint32_t connected = split_link_connected();
    if (opened) {
        sensor.cpi = 0;
        request_id++;
        next_request = now;
    }
    if (display_sensor_settings_receive(request_id, &sensor)) {
        received_at = now;
    }
    if (connected && now >= next_request) {
        display_sensor_settings_request(++request_id);
        next_request = now + SENSOR_REFRESH_MS;
    }

    if (sensor.source >= SPLIT_SLOT_COUNT || !(connected & BIT(sensor.source)) ||
        now - received_at >= SENSOR_EXPIRY_MS) {
        sensor.cpi = 0;
    }
}

static bool read_cpi(char *text, size_t size, const void *data) {
    ARG_UNUSED(data);
    snprintk(text, size, "%u", (unsigned int)sensor.cpi);
    return sensor.cpi != 0;
}

static bool read_report_interval(char *text, size_t size, const void *data) {
    ARG_UNUSED(data);
    snprintk(text, size, "%u ms", (unsigned int)sensor.report_ms);
    return sensor.cpi != 0;
}

/* data is the input processor. */
static bool read_scale(char *text, size_t size, const void *data) {
    struct zmk_input_processor_runtime_config config;
    if (zmk_input_processor_runtime_get_config(data, NULL, &config) || !config.scale_divisor) {
        return false;
    }

    uint64_t scale =
        ((uint64_t)config.scale_multiplier * 100 + config.scale_divisor / 2) / config.scale_divisor;
    if (scale >= 100000) {
        snprintk(text, size, "999x+");
    } else if (scale >= 10000) {
        snprintk(text, size, "%ux", (unsigned int)((scale + 50) / 100));
    } else {
        snprintk(text, size, "%u.%02ux", (unsigned int)scale / 100, (unsigned int)scale % 100);
    }
    return true;
}

static bool read_scroll_layers(char *text, size_t size, const void *data) {
    ARG_UNUSED(data);
    uint32_t layers = zmk_trackball_scroll_layers(SCROLL_PROCESSOR, false);
    size_t used = 0;
    for (int index = 0; index < ZMK_KEYMAP_LAYERS_LEN; index++) {
        zmk_keymap_layer_id_t id = zmk_keymap_layer_index_to_id(index);
        if (id >= 32 || !(layers & BIT(id))) {
            continue;
        }
        int length = snprintk(text + used, size - used, "%s%d", used ? " " : "", index);
        if (length < 0 || (size_t)length >= size - used) {
            snprintk(text, size, "%u enabled", (unsigned int)POPCOUNT(layers));
            return true;
        }
        used += length;
    }
    if (!used) {
        snprintk(text, size, "None");
    }
    return true;
}

/* data is the movement along one axis. */
static bool read_motion(char *text, size_t size, const void *data) {
    snprintk(text, size, "%d", *(const int *)data);
    return true;
}

static const struct ips_metric metrics[] = {
    {.title = "CPI", .read = read_cpi},
    {.title = "Min", .read = read_report_interval},
    {.title = "Move", .read = read_scale, .data = MOUSE_PROCESSOR},
    {.title = "Scroll", .read = read_scale, .data = SCROLL_PROCESSOR},
    {.title = "Scroll layers", .read = read_scroll_layers, .wide = true},
    {.title = "X", .read = read_motion, .data = &dongle_motion[0], .color = COLOR_GOOD},
    {.title = "Y", .read = read_motion, .data = &dongle_motion[1], .color = COLOR_GOOD},
};

void dongle_trackball_page_create(lv_obj_t *page) {
    ips_metrics_create(page, "TRACKBALL", metrics, ARRAY_SIZE(metrics));
}

void dongle_trackball_page_update(bool opened) {
    refresh_sensor(opened);
    ips_metrics_update();
}
