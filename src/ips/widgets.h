#pragma once

#include <stdint.h>

#include <lvgl.h>
#include <zephyr/devicetree.h>

#define SCREEN_WIDTH DT_PROP(DT_CHOSEN(zephyr_display), width)
#define SCREEN_HEIGHT DT_PROP(DT_CHOSEN(zephyr_display), height)
#define HEADER_HEIGHT 18

#define COLOR_BACKGROUND 0x111827
#define COLOR_GRID 0x3b4a60
#define COLOR_TRACK 0x2b3a50
#define COLOR_HEADING 0x9caec0
#define COLOR_VALUE 0xffffff
#define COLOR_ACCENT 0xffe9d6
#define COLOR_BRAND_BACKGROUND 0xfff6e5
#define COLOR_BRAND 0x6b4a3a
#define COLOR_GOOD 0x4ade80
#define COLOR_FAIR 0xfbbf24
#define COLOR_POOR 0xf87171

#define FONT_SMALL (&lv_font_montserrat_10)
#define FONT_NORMAL (&lv_font_montserrat_12)
#define ALIGN_LEFT LV_TEXT_ALIGN_LEFT
#define ALIGN_CENTER LV_TEXT_ALIGN_CENTER
#define ALIGN_RIGHT LV_TEXT_ALIGN_RIGHT

/* Changes a label only when its text differs, because setting it always redraws the label. */
void ips_set_text(lv_obj_t *label, const char *text);

/* An empty page that fills the screen. */
lv_obj_t *ips_make_page(lv_obj_t *screen);
/* The colored header with a centered title. */
void ips_make_title(lv_obj_t *page, const char *title);
lv_obj_t *ips_make_box(lv_obj_t *parent, int x, int y, int width, int height, uint32_t color);
void ips_make_rule(lv_obj_t *parent, int x, int y, int width, int height);
/* A label centered vertically in a table cell. */
lv_obj_t *ips_make_cell(lv_obj_t *parent, int x, int y, int width, int height,
                        const lv_font_t *font, lv_text_align_t align, uint32_t color,
                        const char *text);
/* A bar from zero to maximum. */
lv_obj_t *ips_make_meter(lv_obj_t *parent, int x, int y, int width, int height, int maximum);
