#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <lvgl.h>

/*
 * src/ips drives the XIAO 0.96" IPS display: its backlight, buttons, automatic turn-off and page
 * switching. The keyboard supplies what to show by defining ips_ui. All callbacks run on the
 * display queue, the only place where LVGL may be used.
 */

struct ips_page {
    /* The IPS_* command that opens the page. */
    uint32_t command;
    /* Builds the page. It is deleted when another page opens, so reset any cached drawing state. */
    void (*create)(lv_obj_t *page);
    /* Optional. Runs about every 100 ms while the page is lit. opened is true the first time after
     * the page was created or the display was lit again. */
    void (*update)(bool opened);
    /* Optional. Runs when the page closes or goes dark. It can run twice in a row. */
    void (*stop)(void);
};

struct ips_ui {
    const struct ips_page *pages;
    size_t page_count;
    /* KEY1, IPS_NEXT and IPS_PREV step through this many pages from the start of the array.
     * The rest only open with their own command. The first page is the home page. */
    size_t cycle_count;
    /* Shown at startup for splash_ms, or until a button is pressed. */
    void (*create_splash)(lv_obj_t *page);
    int32_t (*splash_ms)(void);
    /* Time without input before the display turns off. Zero keeps it on. */
    int32_t (*auto_off_ms)(void);
    /* Runs before every screen update, even while the display is dark. */
    void (*tick)(int64_t now);
    /* Runs when KEY1 is held. The home page opens afterwards. */
    void (*key1_held)(void);
};

extern const struct ips_ui ips_ui;
