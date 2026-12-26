#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <lvgl.h>

/*
 * A page that lists titled values, so that a new value only needs a function that formats it.
 *
 * Metrics fill the page from the top left, two to a row, up to four rows. Those that do not fit are
 * left out with a warning. Build a page by calling these from its create and update callbacks. Do
 * any polling in the update callback, before ips_metrics_update.
 */

struct ips_metric {
    const char *title;
    /* Writes the current value to text and returns true, or returns false to show "--". */
    bool (*read)(char *text, size_t size, const void *data);
    /* Passed to read, so that metrics can share a function. */
    const void *data;
    /* Takes a whole row. */
    bool wide;
    /* The value's color as 0xRRGGBB. Zero is the usual white. */
    uint32_t color;
};

/* metrics must stay valid while the page is shown. */
void ips_metrics_create(lv_obj_t *page, const char *title, const struct ips_metric *metrics,
                        size_t count);
void ips_metrics_update(void);
