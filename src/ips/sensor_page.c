#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include "board_sensors.h"
#include "sensor_page.h"
#include "widgets.h"

static lv_obj_t *accel_labels[3];
static lv_obj_t *gyro_labels[3];
static lv_obj_t *mic_meter;
static lv_obj_t *mic_peak_label;

void ips_sensor_page_create(lv_obj_t *page) {
    static const char *const axes[] = {"X", "Y", "Z"};
    const int first = 46;
    const int width = 38;
    ips_make_cell(page, 3, 0, first, 15, FONT_SMALL, ALIGN_LEFT, COLOR_FAIR, "MOTION");
    ips_make_rule(page, 0, 15, SCREEN_WIDTH, 1);
    ips_make_cell(page, 3, 16, first, 17, FONT_SMALL, ALIGN_LEFT, COLOR_HEADING, "ACC g");
    ips_make_rule(page, 0, 33, SCREEN_WIDTH, 1);
    ips_make_cell(page, 3, 34, first, 17, FONT_SMALL, ALIGN_LEFT, COLOR_HEADING, "GYR d/s");
    ips_make_rule(page, 0, 51, SCREEN_WIDTH, 1);
    for (int axis = 0; axis < ARRAY_SIZE(axes); axis++) {
        int x = first + axis * width;
        ips_make_rule(page, x, 0, 1, 51);
        ips_make_cell(page, x + 1, 0, width - 1, 15, FONT_SMALL, ALIGN_CENTER, COLOR_FAIR,
                      axes[axis]);
        accel_labels[axis] = ips_make_cell(page, x + 1, 16, width - 1, 17, FONT_NORMAL,
                                           ALIGN_CENTER, COLOR_VALUE, "--");
        gyro_labels[axis] = ips_make_cell(page, x + 1, 34, width - 1, 17, FONT_NORMAL, ALIGN_CENTER,
                                          COLOR_VALUE, "--");
    }

    ips_make_cell(page, 3, 52, 40, 14, FONT_SMALL, ALIGN_LEFT, COLOR_GOOD, "MIC");
    mic_peak_label =
        ips_make_cell(page, 76, 52, 80, 14, FONT_SMALL, ALIGN_RIGHT, COLOR_HEADING, "Peak --");
    mic_meter = ips_make_meter(page, 4, 67, SCREEN_WIDTH - 8, 9, BOARD_MIC_STEPS);
}

void ips_sensor_page_update(bool opened) {
    ARG_UNUSED(opened);
    struct board_readings readings;
    board_sensors_read(&readings);

    char text[16];
    for (int axis = 0; axis < 3; axis++) {
        if (readings.motion_valid) {
            int mg = readings.acceleration_mg[axis];
            unsigned int tenths = ((mg < 0 ? -mg : mg) + 50) / 100;
            snprintk(text, sizeof(text), "%s%u.%u", mg < 0 && tenths ? "-" : "", tenths / 10,
                     tenths % 10);
            ips_set_text(accel_labels[axis], text);
            snprintk(text, sizeof(text), "%d", readings.angular_rate_dps[axis]);
            ips_set_text(gyro_labels[axis], text);
        } else {
            ips_set_text(accel_labels[axis], "--");
            ips_set_text(gyro_labels[axis], "--");
        }
    }
    lv_bar_set_value(mic_meter, readings.mic_level, LV_ANIM_OFF);
    if (readings.mic_valid) {
        snprintk(text, sizeof(text), "Peak %u", (unsigned int)readings.mic_peak);
        ips_set_text(mic_peak_label, text);
    } else {
        ips_set_text(mic_peak_label, "Peak --");
    }
}
