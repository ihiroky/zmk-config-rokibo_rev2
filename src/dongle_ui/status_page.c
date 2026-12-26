#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/printk.h>

#include <zmk/ble.h>
#include <zmk/endpoints.h>
#include <zmk/keymap.h>

#include "../display_sensor_settings.h"
#include "settings.h"
#include "key_display.h"
#include "motion.h"
#include "pages.h"
#include "../ips/split_link.h"
#include "../ips/widgets.h"

#define SIDE_QUERY_MS 2000
#define SIDE_QUERY_LIMIT 5

BUILD_ASSERT(SPLIT_SLOT_COUNT == 2, "The status table shows one left and one right half");

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

LV_IMAGE_DECLARE(rokibo_header);

static lv_obj_t *host_label;
#define SIGNAL_BARS 4
#define VALUE_UNKNOWN INT_MIN
struct half_row {
    lv_obj_t *side;
    lv_obj_t *battery_bar;
    lv_obj_t *battery;
    lv_obj_t *signal_bars[SIGNAL_BARS];
    lv_obj_t *rssi;
    lv_obj_t *drops;
    /* Last drawn values. Setting a style redraws the object even if it is unchanged. */
    int battery_shown;
    uint32_t battery_color_shown;
    int rssi_shown;
};
static struct half_row half_rows[SPLIT_SLOT_COUNT];
static lv_obj_t *layer_label;
static lv_obj_t *layout_label;
static lv_obj_t *modifiers_label;
static lv_obj_t *key_label;
#define ARROW_SIZE 11
static lv_obj_t *motion_arrow;
static lv_point_precise_t motion_arrow_points[5];
static lv_obj_t *motion_label;

/* The BLE slot of the right half, or -1 until it has answered once. */
static int8_t right_slot = -1;

static int side_load(const char *name, size_t len, settings_read_cb read_cb, void *cb_arg) {
    if (strcmp(name, "right") != 0) {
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
    if (bytes == sizeof(stored) && stored < SPLIT_SLOT_COUNT) {
        right_slot = stored;
    }
    return 0;
}

SETTINGS_STATIC_HANDLER_DEFINE(rokibo_split_side, "rokibo_side", NULL, side_load, NULL, NULL);

/* Only the right half has the trackball, so the slot that answers a sensor query is the right. */
static void identify_right_half(uint32_t connected) {
    static uint32_t request_id = BIT(31);
    static uint8_t queries_left;
    static int64_t next_query;
    /* Never equal to the first count, so that the first call always checks. */
    static uint32_t checked_connections = UINT32_MAX;
    struct display_sensor_settings reply;
    int64_t now = k_uptime_get();
    uint32_t connections = split_link_connection_count();

    if (connections != checked_connections) {
        checked_connections = connections;
        queries_left = SIDE_QUERY_LIMIT;
        next_query = now;
    }
    if (!queries_left || !connected) {
        return;
    }
    if (display_sensor_settings_receive(request_id, &reply) && reply.source < SPLIT_SLOT_COUNT) {
        queries_left = 0;
        if (right_slot != reply.source) {
            right_slot = reply.source;
            int err = settings_save_one("rokibo_side/right", &reply.source, sizeof(reply.source));
            if (err) {
                LOG_WRN("Unable to save the right half's slot: %d", err);
            }
        }
        return;
    }
    if (now >= next_query) {
        display_sensor_settings_request(++request_id);
        queries_left--;
        next_query = now + SIDE_QUERY_MS;
    }
}

static void show_battery(struct half_row *row, int level) {
    /* The limits can change while the level stays the same. */
    uint32_t shade = level == VALUE_UNKNOWN                   ? COLOR_HEADING
                     : level >= dongle_display_battery_good() ? COLOR_GOOD
                     : level >= dongle_display_battery_low()  ? COLOR_FAIR
                                                              : COLOR_POOR;
    if (row->battery_shown == level && row->battery_color_shown == shade) {
        return;
    }
    row->battery_shown = level;
    row->battery_color_shown = shade;
    lv_color_t color = lv_color_hex(shade);
    if (level == VALUE_UNKNOWN) {
        lv_bar_set_value(row->battery_bar, 0, LV_ANIM_OFF);
        lv_label_set_text(row->battery, "--");
        lv_obj_set_style_text_color(row->battery, color, 0);
        return;
    }
    lv_bar_set_value(row->battery_bar, level, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(row->battery_bar, color, LV_PART_INDICATOR);
    lv_label_set_text_fmt(row->battery, "%d%%", level);
    lv_obj_set_style_text_color(row->battery, color, 0);
}

static void show_rssi(struct half_row *row, int rssi) {
    if (row->rssi_shown == rssi) {
        return;
    }
    row->rssi_shown = rssi;
    int bars = 0;
    uint32_t color = COLOR_HEADING;
    if (rssi == VALUE_UNKNOWN) {
        lv_label_set_text(row->rssi, "--");
    } else {
        bars = rssi >= -60 ? 4 : rssi >= -70 ? 3 : rssi >= -80 ? 2 : 1;
        color = bars >= 3 ? COLOR_GOOD : bars == 2 ? COLOR_FAIR : COLOR_POOR;
        lv_label_set_text_fmt(row->rssi, "%d", rssi);
    }
    lv_obj_set_style_text_color(row->rssi, lv_color_hex(color), 0);
    for (int i = 0; i < SIGNAL_BARS; i++) {
        lv_obj_set_style_bg_color(row->signal_bars[i], lv_color_hex(i < bars ? color : COLOR_TRACK),
                                  0);
    }
}

static void update_halves(void) {
    uint32_t connected = split_link_connected();
    identify_right_half(connected);
    split_link_measure_rssi();

    for (int index = 0; index < SPLIT_SLOT_COUNT; index++) {
        struct half_row *row = &half_rows[index];
        /* Left is always the first row. Slot numbers remain until the right half is known. */
        int slot = right_slot < 0 ? index : index == 0 ? !right_slot : right_slot;
        ips_set_text(row->side, right_slot < 0 ? (index ? "2" : "1") : (index ? "R" : "L"));

        bool online = connected & BIT(slot);
        uint8_t level;
        bool battery_known = online && split_link_battery(slot, &level);
        show_battery(row, battery_known ? level : VALUE_UNKNOWN);
        int rssi = split_link_rssi(slot);
        show_rssi(row, online && rssi ? rssi : VALUE_UNKNOWN);

        char text[8];
        unsigned int drops = split_link_drops(slot);
        snprintk(text, sizeof(text), "%u", drops);
        ips_set_text(row->drops, drops >= 100 ? "99+" : text);
    }
}

/* Points the arrow in the nearest of eight directions. Positive Y is down, as on the screen. */
static void point_arrow(int x, int y) {
    /* An axis counts when it is over tan(22.5 degrees), about 5/12, of the other. */
    int dx = abs(x) * 12 > abs(y) * 5 ? (x > 0 ? 1 : -1) : 0;
    int dy = abs(y) * 12 > abs(x) * 5 ? (y > 0 ? 1 : -1) : 0;
    const int center = ARROW_SIZE / 2;
    const int reach = dx && dy ? 4 : 5;
    const int head = dx && dy ? 6 : 4;
    const int tip_x = center + dx * reach;
    const int tip_y = center + dy * reach;
    /* The barbs are the backward direction turned 45 degrees each way. */
    const int barb_x[] = {CLAMP(dy - dx, -1, 1), CLAMP(-dx - dy, -1, 1)};
    const int barb_y[] = {CLAMP(-dx - dy, -1, 1), CLAMP(dx - dy, -1, 1)};
    const lv_point_precise_t points[] = {
        {center - dx * reach, center - dy * reach},           {tip_x, tip_y},
        {tip_x + barb_x[0] * head, tip_y + barb_y[0] * head}, {tip_x, tip_y},
        {tip_x + barb_x[1] * head, tip_y + barb_y[1] * head},
    };
    BUILD_ASSERT(sizeof(points) == sizeof(motion_arrow_points));
    if (memcmp(points, motion_arrow_points, sizeof(points)) != 0) {
        memcpy(motion_arrow_points, points, sizeof(points));
        lv_line_set_points(motion_arrow, motion_arrow_points, ARRAY_SIZE(motion_arrow_points));
    }
}

/* Shares the key's cell. A key takes priority because it may only be shown for a moment. */
static void show_motion(bool key_shown) {
    const int x = dongle_motion[0];
    const int y = dongle_motion[1];
    const bool visible = !key_shown && (x || y);
    if (visible) {
        point_arrow(x, y);
        char text[8];
        snprintk(text, sizeof(text), "%d", MIN((int)lv_sqrt32(x * x + y * y), MOTION_LIMIT));
        ips_set_text(motion_label, text);
    }
    if (visible == lv_obj_has_flag(motion_label, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_update_flag(motion_label, LV_OBJ_FLAG_HIDDEN, !visible);
        lv_obj_update_flag(motion_arrow, LV_OBJ_FLAG_HIDDEN, !visible);
    }
}

void dongle_status_page_update(bool opened) {
    ARG_UNUSED(opened);
    char text[64];
    struct zmk_endpoint_instance endpoint = zmk_endpoint_get_selected();

    switch (endpoint.transport) {
    case ZMK_TRANSPORT_USB:
        ips_set_text(host_label, "USB");
        break;
    case ZMK_TRANSPORT_BLE:
        snprintk(text, sizeof(text), "BT %d", endpoint.ble.profile_index + 1);
        ips_set_text(host_label, text);
        break;
    default:
        snprintk(text, sizeof(text), "BT %u %s", (uint8_t)(zmk_ble_active_profile_index() + 1),
                 zmk_ble_active_profile_is_open() ? "OPEN" : "OFF");
        ips_set_text(host_label, text);
        break;
    }

    update_halves();

    zmk_keymap_layer_index_t layer = zmk_keymap_highest_layer_active();
    const char *name = zmk_keymap_layer_name(zmk_keymap_layer_index_to_id(layer));
    snprintk(text, sizeof(text), "%u %s", (unsigned int)layer, name ? name : "");
    ips_set_text(layer_label, text);

    char modifiers[24];
    char key[16];
    dongle_key_display_text(modifiers, sizeof(modifiers), key, sizeof(key));
    ips_set_text(layout_label, dongle_display_layout_us() ? "US" : "JIS");
    ips_set_text(modifiers_label, modifiers);
    if (strcmp(lv_label_get_text(key_label), key) != 0) {
        size_t length = strlen(key);
        lv_obj_set_style_text_font(key_label,
                                   length <= 3   ? &lv_font_montserrat_16
                                   : length <= 6 ? &lv_font_montserrat_12
                                                 : &lv_font_montserrat_10,
                                   0);
        lv_label_set_text(key_label, key);
    }
    show_motion(key[0] != '\0');
}

/* Status table columns: side, battery, signal strength and disconnections. */
#define BATTERY_X 15
#define SIGNAL_X 75
#define DROP_X 127
#define HEADING_Y HEADER_HEIGHT
#define HEADING_HEIGHT 11
#define ROW_HEIGHT 17
#define ROW_Y(row) (HEADING_Y + HEADING_HEIGHT + (row) * ROW_HEIGHT)
#define FOOTER_Y ROW_Y(SPLIT_SLOT_COUNT)
#define FOOTER_HEIGHT (SCREEN_HEIGHT - FOOTER_Y)

static void make_half_row(lv_obj_t *page, int index) {
    struct half_row *row = &half_rows[index];
    int y = ROW_Y(index);
    ips_make_rule(page, 0, y, SCREEN_WIDTH, 1);
    y++;
    int height = ROW_HEIGHT - 1;

    row->side =
        ips_make_cell(page, 0, y, BATTERY_X, height, FONT_NORMAL, ALIGN_CENTER, COLOR_ACCENT, "");
    row->battery_bar = ips_make_meter(page, BATTERY_X + 4, y + 4, 22, 8, 100);
    row->battery = ips_make_cell(page, BATTERY_X + 27, y, SIGNAL_X - BATTERY_X - 29, height,
                                 FONT_NORMAL, ALIGN_RIGHT, COLOR_HEADING, "");
    for (int i = 0; i < SIGNAL_BARS; i++) {
        int bar_height = 3 + i * 3;
        row->signal_bars[i] = ips_make_box(page, SIGNAL_X + 4 + i * 5, y + 14 - bar_height, 4,
                                           bar_height, COLOR_TRACK);
    }
    row->rssi = ips_make_cell(page, SIGNAL_X + 24, y, DROP_X - SIGNAL_X - 26, height, FONT_NORMAL,
                              ALIGN_RIGHT, COLOR_HEADING, "");
    row->drops = ips_make_cell(page, DROP_X + 1, y, SCREEN_WIDTH - DROP_X - 1, height, FONT_NORMAL,
                               ALIGN_CENTER, COLOR_VALUE, "");
    row->battery_shown = row->rssi_shown = INT_MAX;
}

void dongle_status_page_create(lv_obj_t *page) {
    ips_make_box(page, 0, 0, SCREEN_WIDTH, HEADER_HEIGHT, COLOR_BRAND_BACKGROUND);
    lv_obj_t *brand = lv_image_create(page);
    lv_image_set_src(brand, &rokibo_header);
    lv_obj_set_pos(brand, 2, 0);
    host_label =
        ips_make_cell(page, 76, 0, 56, HEADER_HEIGHT, FONT_SMALL, ALIGN_RIGHT, COLOR_BRAND, "");
    ips_make_rule(page, 135, 3, 1, HEADER_HEIGHT - 6);
    layout_label =
        ips_make_cell(page, 137, 0, 22, HEADER_HEIGHT, FONT_SMALL, ALIGN_CENTER, COLOR_BRAND, "");

    ips_make_cell(page, BATTERY_X, HEADING_Y, SIGNAL_X - BATTERY_X, HEADING_HEIGHT, FONT_SMALL,
                  ALIGN_CENTER, COLOR_HEADING, "BAT");
    ips_make_cell(page, SIGNAL_X, HEADING_Y, DROP_X - SIGNAL_X, HEADING_HEIGHT, FONT_SMALL,
                  ALIGN_CENTER, COLOR_HEADING, "RSSI");
    ips_make_cell(page, DROP_X + 1, HEADING_Y, SCREEN_WIDTH - DROP_X - 1, HEADING_HEIGHT,
                  FONT_SMALL, ALIGN_CENTER, COLOR_HEADING, "DROP");
    for (int row = 0; row < SPLIT_SLOT_COUNT; row++) {
        make_half_row(page, row);
    }
    static const uint8_t columns[] = {BATTERY_X, SIGNAL_X, DROP_X};
    for (size_t i = 0; i < ARRAY_SIZE(columns); i++) {
        ips_make_rule(page, columns[i], HEADING_Y, 1, FOOTER_Y - HEADING_Y);
    }

    ips_make_rule(page, 0, FOOTER_Y, SCREEN_WIDTH, 1);
    ips_make_rule(page, 64, FOOTER_Y, 1, FOOTER_HEIGHT);
    ips_make_rule(page, 112, FOOTER_Y, 1, FOOTER_HEIGHT);
    layer_label = ips_make_cell(page, 3, FOOTER_Y + 1, 60, FOOTER_HEIGHT - 1, FONT_SMALL,
                                ALIGN_LEFT, COLOR_HEADING, "");
    lv_label_set_long_mode(layer_label, LV_LABEL_LONG_MODE_DOTS);
    modifiers_label = ips_make_cell(page, 65, FOOTER_Y + 1, 47, FOOTER_HEIGHT - 1, FONT_SMALL,
                                    ALIGN_CENTER, COLOR_HEADING, "");
    /* The key's font changes with its length, so let the label follow its content. */
    key_label = lv_label_create(page);
    lv_obj_set_style_text_color(key_label, lv_color_hex(COLOR_ACCENT), 0);
    lv_label_set_text(key_label, "");
    lv_obj_align(key_label, LV_ALIGN_CENTER, 136 - SCREEN_WIDTH / 2,
                 FOOTER_Y + 1 + FOOTER_HEIGHT / 2 - SCREEN_HEIGHT / 2);

    motion_arrow = lv_line_create(page);
    lv_obj_set_pos(motion_arrow, 116, FOOTER_Y + 1 + (FOOTER_HEIGHT - ARROW_SIZE) / 2);
    lv_obj_set_size(motion_arrow, ARROW_SIZE, ARROW_SIZE);
    lv_obj_set_style_line_color(motion_arrow, lv_color_hex(COLOR_GOOD), 0);
    lv_obj_set_style_line_width(motion_arrow, 2, 0);
    lv_obj_add_flag(motion_arrow, LV_OBJ_FLAG_HIDDEN);
    /* The previous page's arrow is gone, so make the next one set its points. */
    memset(motion_arrow_points, 0, sizeof(motion_arrow_points));
    motion_label = ips_make_cell(page, 129, FOOTER_Y + 1, 29, FOOTER_HEIGHT - 1, FONT_SMALL,
                                 ALIGN_RIGHT, COLOR_VALUE, "");
    lv_obj_add_flag(motion_label, LV_OBJ_FLAG_HIDDEN);
}
