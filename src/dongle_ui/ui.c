#include <zephyr/kernel.h>

#include <dt-bindings/rokibo/display.h>

#include "settings.h"
#include "motion.h"
#include "pages.h"
#include "../ips/board_sensors.h"
#include "../ips/display.h"
#include "../ips/sensor_page.h"

LV_IMAGE_DECLARE(rokibo_logo);

static void create_logo(lv_obj_t *page) {
    lv_obj_t *logo = lv_image_create(page);
    lv_image_set_src(logo, &rokibo_logo);
    lv_obj_center(logo);
}

static const struct ips_page pages[] = {
    {
        .command = IPS_STATUS,
        .create = dongle_status_page_create,
        .update = dongle_status_page_update,
    },
    {
        .command = IPS_BALL,
        .create = dongle_trackball_page_create,
        .update = dongle_trackball_page_update,
    },
    {
        .command = IPS_SENSOR,
        .create = ips_sensor_page_create,
        .update = ips_sensor_page_update,
        .stop = board_sensors_stop,
    },
    {
        .command = IPS_LOGO,
        .create = create_logo,
    },
};

const struct ips_ui ips_ui = {
    .pages = pages,
    .page_count = ARRAY_SIZE(pages),
    /* All but the logo. */
    .cycle_count = ARRAY_SIZE(pages) - 1,
    .create_splash = create_logo,
    .splash_ms = dongle_display_logo_ms,
    .auto_off_ms = dongle_display_auto_off_ms,
    .tick = dongle_motion_tick,
    .key1_held = dongle_display_toggle_layout,
};
