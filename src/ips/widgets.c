#include <string.h>

#include "widgets.h"

void ips_set_text(lv_obj_t *label, const char *text) {
    if (strcmp(lv_label_get_text(label), text) != 0) {
        lv_label_set_text(label, text);
    }
}

lv_obj_t *ips_make_page(lv_obj_t *screen) {
    lv_obj_t *page = lv_obj_create(screen);
    lv_obj_remove_style_all(page);
    lv_obj_set_size(page, lv_pct(100), lv_pct(100));
    lv_obj_remove_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    return page;
}

void ips_make_title(lv_obj_t *page, const char *title) {
    ips_make_box(page, 0, 0, SCREEN_WIDTH, HEADER_HEIGHT, COLOR_BRAND_BACKGROUND);
    ips_make_cell(page, 0, 0, SCREEN_WIDTH, HEADER_HEIGHT, FONT_NORMAL, ALIGN_CENTER, COLOR_BRAND,
                  title);
}

lv_obj_t *ips_make_box(lv_obj_t *parent, int x, int y, int width, int height, uint32_t color) {
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_pos(box, x, y);
    lv_obj_set_size(box, width, height);
    lv_obj_set_style_bg_color(box, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    return box;
}

void ips_make_rule(lv_obj_t *parent, int x, int y, int width, int height) {
    ips_make_box(parent, x, y, width, height, COLOR_GRID);
}

lv_obj_t *ips_make_cell(lv_obj_t *parent, int x, int y, int width, int height,
                        const lv_font_t *font, lv_text_align_t align, uint32_t color,
                        const char *text) {
    lv_obj_t *label = lv_label_create(parent);
    int line = lv_font_get_line_height(font);
    lv_obj_set_pos(label, x, y + (height - line + 1) / 2);
    lv_obj_set_size(label, width, line);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_CLIP);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_align(label, align, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_label_set_text(label, text);
    return label;
}

lv_obj_t *ips_make_meter(lv_obj_t *parent, int x, int y, int width, int height, int maximum) {
    lv_obj_t *bar = lv_bar_create(parent);
    lv_obj_set_pos(bar, x, y);
    lv_obj_set_size(bar, width, height);
    lv_obj_set_style_bg_color(bar, lv_color_hex(COLOR_TRACK), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, lv_color_hex(COLOR_GOOD), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_bar_set_range(bar, 0, maximum);
    return bar;
}
