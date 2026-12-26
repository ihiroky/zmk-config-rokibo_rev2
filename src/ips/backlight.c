#include <errno.h>
#include <string.h>

#include <zephyr/drivers/display.h>
#include <zephyr/drivers/led.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>

#include "backlight.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

/* Displays in use have their choices saved under this name. */
#define SETTINGS_NAME "rokibo_backlight"

static bool backlight_on = true;
static bool switched_on = true;
static const uint8_t brightness_levels[] = {100, 75, 50, 25};
static uint8_t brightness_index;

static int backlight_load(const char *name, size_t len, settings_read_cb read_cb, void *cb_arg) {
    const bool is_step = strcmp(name, "step") == 0;
    if (!is_step && strcmp(name, "on") != 0) {
        return -ENOENT;
    }
    uint8_t stored;
    if (len != sizeof(stored)) {
        return -EINVAL;
    }
    ssize_t bytes = read_cb(cb_arg, &stored, sizeof(stored));
    if (bytes < 0) {
        return bytes;
    }
    if (bytes != sizeof(stored)) {
        return 0;
    }
    if (!is_step) {
        switched_on = stored != 0;
    } else if (stored < ARRAY_SIZE(brightness_levels)) {
        brightness_index = stored;
    }
    return 0;
}

SETTINGS_STATIC_HANDLER_DEFINE(ips_backlight, SETTINGS_NAME, NULL, backlight_load, NULL, NULL);

static int backlight_set(uint8_t percent) {
    const struct device *dev = DEVICE_DT_GET(DT_PARENT(DT_NODELABEL(ips_backlight)));
    uint8_t index = DT_NODE_CHILD_IDX(DT_NODELABEL(ips_backlight));
    int err = led_set_brightness(dev, index, percent);
    if (err) {
        LOG_WRN("Unable to set backlight brightness: %d", err);
    }
    return err;
}

void ips_backlight_start(void) { backlight_set(brightness_levels[brightness_index]); }

bool ips_backlight_lit(void) { return backlight_on; }

bool ips_backlight_switched_on(void) { return switched_on; }

void ips_backlight_set_lit(bool lit) {
    if (lit == backlight_on) {
        return;
    }
    /* Also stop driving the pixels, so that a still image does not stay on the dark panel. */
    const struct device *panel = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));
    if (lit) {
        display_blanking_off(panel);
    }
    if (backlight_set(lit ? brightness_levels[brightness_index] : 0) == 0) {
        backlight_on = lit;
    }
    if (!backlight_on) {
        display_blanking_on(panel);
    }
}

void ips_backlight_switch(bool on) {
    ips_backlight_set_lit(on);
    if (on == switched_on) {
        return;
    }
    switched_on = on;
    uint8_t stored = on;
    int err = settings_save_one(SETTINGS_NAME "/on", &stored, sizeof(stored));
    if (err) {
        LOG_WRN("Unable to save display state: %d", err);
    }
}

int ips_backlight_step(unsigned int steps) {
    uint8_t step = (brightness_index + steps) % ARRAY_SIZE(brightness_levels);
    ips_backlight_set_lit(true);
    int err = backlight_set(brightness_levels[step]);
    if (err) {
        return err;
    }
    brightness_index = step;
    err = settings_save_one(SETTINGS_NAME "/step", &step, sizeof(step));
    if (err) {
        LOG_WRN("Unable to save backlight brightness: %d", err);
    }
    return brightness_levels[step];
}
