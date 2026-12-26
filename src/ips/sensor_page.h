#pragma once

#include <stdbool.h>

#include <lvgl.h>

/* Shows the display board's motion sensor and microphone. Set board_sensors_stop as the page's
 * stop callback, so that they only run while the page is lit. */
void ips_sensor_page_create(lv_obj_t *page);
void ips_sensor_page_update(bool opened);
