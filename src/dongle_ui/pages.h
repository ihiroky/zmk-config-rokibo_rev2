#pragma once

#include <stdbool.h>

#include <lvgl.h>

/* The create and update callbacks of the dongle's own pages. */
void dongle_status_page_create(lv_obj_t *page);
void dongle_status_page_update(bool opened);
void dongle_trackball_page_create(lv_obj_t *page);
void dongle_trackball_page_update(bool opened);
