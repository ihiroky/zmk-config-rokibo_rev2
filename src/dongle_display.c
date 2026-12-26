#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include <lvgl.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/drivers/display.h>
#include <zephyr/drivers/led.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/printk.h>

#include <zmk/ble.h>
#include <zmk/display/status_screen.h>
#include <zmk/endpoints.h>
#include <zmk/event_manager.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/keymap.h>
#include <zmk/pointing/input_processor_runtime.h>
#include <zmk/pointing/trackball_scroll.h>
#include <zmk/split/central.h>
#include <zmk/split/transport/central.h>

#include <dt-bindings/rokibo/display.h>

#include "display_sensor_settings.h"
#include "dongle_board_sensors.h"
#include "dongle_display.h"
#include "dongle_display_settings.h"
#include "dongle_key_display.h"

#define SPLIT_SLOT_COUNT CONFIG_ZMK_SPLIT_BLE_CENTRAL_PERIPHERALS
#define SENSOR_REFRESH_MS 2000
#define SENSOR_EXPIRY_MS 4000
#define DISPLAY_KEY_HOLD_MS 700
#define BRIGHTNESS_NOTICE_MS 1100
#define RSSI_REFRESH_MS 1000
#define SIDE_QUERY_MS 2000
#define SIDE_QUERY_LIMIT 5
#define MOTION_LINGER_MS 700
#define MOTION_LIMIT 9999

#define SCREEN_WIDTH DT_PROP(DT_CHOSEN(zephyr_display), width)
#define SCREEN_HEIGHT DT_PROP(DT_CHOSEN(zephyr_display), height)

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

BUILD_ASSERT(SPLIT_SLOT_COUNT == 2, "The status table shows one left and one right half");

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

LV_IMAGE_DECLARE(rokibo_logo);
LV_IMAGE_DECLARE(rokibo_header);

static lv_obj_t *splash_page;
static int64_t splash_end;
/* Stepping through the pages covers those before PAGE_COUNT. The logo has its own command. */
enum display_page { PAGE_STATUS, PAGE_TRACKBALL, PAGE_SENSORS, PAGE_COUNT, PAGE_LOGO };
static enum display_page current_page = PAGE_STATUS;
static lv_obj_t *display_root;
static lv_obj_t *active_page;
static void show_page(enum display_page page);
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
static lv_obj_t *cpi_label;
static lv_obj_t *cursor_scale_label;
static lv_obj_t *scroll_scale_label;
static lv_obj_t *report_interval_label;
static lv_obj_t *scroll_layers_label;
static lv_obj_t *motion_axis_labels[2];
static lv_obj_t *accel_labels[3];
static lv_obj_t *gyro_labels[3];
static lv_obj_t *mic_meter;
static lv_obj_t *mic_peak_label;
static lv_obj_t *brightness_notice;
static int64_t brightness_notice_end;

static const struct device *const mouse_processor =
    DEVICE_DT_GET(DT_NODELABEL(mouse_runtime_input_processor));
static const struct device *const scroll_processor =
    DEVICE_DT_GET(DT_NODELABEL(scroll_runtime_input_processor));

static atomic_t page_presses;
static atomic_t layout_presses;
static atomic_t backlight_presses;
static atomic_t brightness_presses;
static bool backlight_on = true;
/* The user's saved choice. While off, the display only lights for the logo at startup and for a
 * while after a page or brightness control, and typing does not light it or keep it lit. */
static bool switched_on = true;
static atomic_t activity;
static int64_t last_activity;
K_MSGQ_DEFINE(display_commands, sizeof(uint32_t), 8, 4);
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

SETTINGS_STATIC_HANDLER_DEFINE(rokibo_backlight, "rokibo_backlight", NULL, backlight_load, NULL,
                               NULL);

static int backlight_set(uint8_t percent) {
    const struct device *dev = DEVICE_DT_GET(DT_PARENT(DT_NODELABEL(rokibo_lcd_backlight)));
    uint8_t index = DT_NODE_CHILD_IDX(DT_NODELABEL(rokibo_lcd_backlight));
    int err = led_set_brightness(dev, index, percent);
    if (err) {
        LOG_WRN("Unable to set backlight brightness: %d", err);
    }
    return err;
}

static void display_key_pressed(struct input_event *event, void *user_data) {
    static int64_t down_at[] = {-1, -1};
    ARG_UNUSED(user_data);
    if (event->type != INPUT_EV_KEY || (event->code != INPUT_KEY_1 && event->code != INPUT_KEY_2)) {
        return;
    }
    bool key2 = event->code == INPUT_KEY_2;
    int64_t now = k_uptime_get();
    if (event->value) {
        down_at[key2] = now;
    } else if (down_at[key2] >= 0) {
        atomic_t *press = key2 ? &backlight_presses : &page_presses;
        atomic_t *hold = key2 ? &brightness_presses : &layout_presses;
        atomic_inc(now - down_at[key2] >= DISPLAY_KEY_HOLD_MS ? hold : press);
        down_at[key2] = -1;
    }
}

INPUT_CALLBACK_DEFINE(DEVICE_DT_GET(DT_NODELABEL(rokibo_display_keys)), display_key_pressed, NULL);

static void input_activity(struct input_event *event, void *user_data) {
    ARG_UNUSED(user_data);
    /* The display's own buttons decide for themselves whether to light it. */
    if (event->dev != DEVICE_DT_GET(DT_NODELABEL(rokibo_display_keys))) {
        atomic_set(&activity, 1);
    }
}

INPUT_CALLBACK_DEFINE(NULL, input_activity, NULL);

/* Sensor counts since the last screen update. */
static atomic_t motion_counts[2];

/* Input callbacks run in name order. This name sorts before ZMK's input_handler_N, whose
 * processors rewrite the event, so the counts are the sensor's own even while scrolling. */
static void count_motion(struct input_event *event, void *user_data) {
    ARG_UNUSED(user_data);
    if (event->type == INPUT_EV_REL && (event->code == INPUT_REL_X || event->code == INPUT_REL_Y)) {
        atomic_add(&motion_counts[event->code == INPUT_REL_Y], event->value);
    }
}

INPUT_CALLBACK_DEFINE(DEVICE_DT_GET(DT_NODELABEL(trackball_input)), count_motion, NULL);

/* The movement in the latest screen update that had any, kept briefly so that it can be read. */
static int motion_shown[2];
static int64_t motion_end;

static void update_motion(int64_t now) {
    int x = atomic_set(&motion_counts[0], 0);
    int y = atomic_set(&motion_counts[1], 0);
    if (x || y) {
        motion_shown[0] = CLAMP(x, -MOTION_LIMIT, MOTION_LIMIT);
        motion_shown[1] = CLAMP(y, -MOTION_LIMIT, MOTION_LIMIT);
        motion_end = now + MOTION_LINGER_MS;
    } else if (now >= motion_end) {
        motion_shown[0] = motion_shown[1] = 0;
    }
}

static int key_activity(const zmk_event_t *event) {
    ARG_UNUSED(event);
    atomic_set(&activity, 1);
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(rokibo_display_activity, key_activity);
ZMK_SUBSCRIPTION(rokibo_display_activity, zmk_position_state_changed);

void dongle_display_command(uint32_t command) {
    k_msgq_put(&display_commands, &command, K_NO_WAIT);
}

static void set_lit(bool lit) {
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

/* Turns the display on or off at the user's request and remembers the choice. */
static void switch_display(bool on) {
    set_lit(on);
    if (on == switched_on) {
        return;
    }
    switched_on = on;
    uint8_t stored = on;
    int err = settings_save_one("rokibo_backlight/on", &stored, sizeof(stored));
    if (err) {
        LOG_WRN("Unable to save display state: %d", err);
    }
}

/* Exported by the ZMK split BLE central in the pinned revision. */
int peripheral_slot_index_for_conn(struct bt_conn *conn);

/* Zero denotes an untracked connection. The display queue reads the atomic counters. */
static uint8_t slot_by_conn[CONFIG_BT_MAX_CONN];
static atomic_t split_drops[SPLIT_SLOT_COUNT];
static atomic_t side_check_needed = ATOMIC_INIT(1);

static void split_connected(struct bt_conn *conn, uint8_t err) {
    /* Zephyr calls static listeners after ZMK's registered split callbacks. */
    int slot = err ? -1 : peripheral_slot_index_for_conn(conn);
    slot_by_conn[bt_conn_index(conn)] = slot >= 0 && slot < SPLIT_SLOT_COUNT ? slot + 1 : 0;
    if (slot >= 0) {
        atomic_set(&side_check_needed, 1);
    }
}

static void split_disconnected(struct bt_conn *conn, uint8_t reason) {
    ARG_UNUSED(reason);
    uint8_t index = bt_conn_index(conn);
    uint8_t slot = slot_by_conn[index];
    slot_by_conn[index] = 0;

    /* ZMK has already released its slot. Use the mapping captured at connection. */
    if (slot && atomic_get(&split_drops[slot - 1]) < 100) {
        atomic_inc(&split_drops[slot - 1]);
    }
}

BT_CONN_CB_DEFINE(rokibo_display_split_cb) = {
    .connected = split_connected,
    .disconnected = split_disconnected,
};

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
    struct display_sensor_settings reply;
    int64_t now = k_uptime_get();

    if (atomic_set(&side_check_needed, 0)) {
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

/* Smoothed signal strength for each slot. Zero means there is no measurement. */
static int split_rssi[SPLIT_SLOT_COUNT];

static bool read_rssi(struct bt_conn *conn, int8_t *rssi) {
    uint16_t handle;
    if (bt_hci_get_conn_handle(conn, &handle)) {
        return false;
    }
    struct net_buf *command =
        bt_hci_cmd_create(BT_HCI_OP_READ_RSSI, sizeof(struct bt_hci_cp_read_rssi));
    if (!command) {
        return false;
    }
    struct bt_hci_cp_read_rssi *params = net_buf_add(command, sizeof(*params));
    params->handle = sys_cpu_to_le16(handle);

    struct net_buf *response;
    if (bt_hci_cmd_send_sync(BT_HCI_OP_READ_RSSI, command, &response)) {
        return false;
    }
    *rssi = ((struct bt_hci_rp_read_rssi *)response->data)->rssi;
    net_buf_unref(response);
    /* 127 is "not available". The controller starts at the same value with its sign inverted. */
    return *rssi < 0 && *rssi > -127;
}

static void measure_connection(struct bt_conn *conn, void *user_data) {
    uint32_t *measured = user_data;
    uint8_t slot = slot_by_conn[bt_conn_index(conn)];
    int8_t rssi;
    if (!slot || !read_rssi(conn, &rssi)) {
        return;
    }
    int *average = &split_rssi[slot - 1];
    *average = *average ? DIV_ROUND_CLOSEST(*average * 3 + rssi, 4) : rssi;
    *measured |= BIT(slot - 1);
}

static void update_rssi(void) {
    static int64_t next_read;
    int64_t now = k_uptime_get();
    if (now < next_read) {
        return;
    }
    next_read = now + RSSI_REFRESH_MS;

    uint32_t measured = 0;
    bt_conn_foreach(BT_CONN_TYPE_LE, measure_connection, &measured);
    for (int slot = 0; slot < SPLIT_SLOT_COUNT; slot++) {
        if (!(measured & BIT(slot))) {
            split_rssi[slot] = 0;
        }
    }
}

static void set_text(lv_obj_t *label, const char *text) {
    if (strcmp(lv_label_get_text(label), text) != 0) {
        lv_label_set_text(label, text);
    }
}

static uint32_t connected_slots(void) {
    uint8_t sources[SPLIT_SLOT_COUNT];
    uint32_t connected = 0;
    STRUCT_SECTION_FOREACH(zmk_split_transport_central, transport) {
        if (transport->api->get_available_source_ids && transport->api->get_status &&
            transport->api->get_status().enabled) {
            int count = transport->api->get_available_source_ids(sources);
            for (int i = 0; i < count; i++) {
                connected |= BIT(sources[i]);
            }
        }
    }
    return connected;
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
    uint32_t connected = connected_slots();
    identify_right_half(connected);
    update_rssi();

    for (int index = 0; index < SPLIT_SLOT_COUNT; index++) {
        struct half_row *row = &half_rows[index];
        /* Left is always the first row. Slot numbers remain until the right half is known. */
        int slot = right_slot < 0 ? index : index == 0 ? !right_slot : right_slot;
        set_text(row->side, right_slot < 0 ? (index ? "2" : "1") : (index ? "R" : "L"));

        bool online = connected & BIT(slot);
        uint8_t level;
        /* ZMK initializes the cache to zero and clears it to zero on disconnect. */
        bool battery_known = online &&
                             !zmk_split_central_get_peripheral_battery_level(slot, &level) &&
                             level > 0 && level <= 100;
        show_battery(row, battery_known ? level : VALUE_UNKNOWN);
        show_rssi(row, online && split_rssi[slot] ? split_rssi[slot] : VALUE_UNKNOWN);

        char text[8];
        unsigned int drops = atomic_get(&split_drops[slot]);
        snprintk(text, sizeof(text), "%u", drops);
        set_text(row->drops, drops >= 100 ? "99+" : text);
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
        {center - dx * reach, center - dy * reach},
        {tip_x, tip_y},
        {tip_x + barb_x[0] * head, tip_y + barb_y[0] * head},
        {tip_x, tip_y},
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
    const int x = motion_shown[0];
    const int y = motion_shown[1];
    const bool visible = !key_shown && (x || y);
    if (visible) {
        point_arrow(x, y);
        char text[8];
        snprintk(text, sizeof(text), "%d", MIN((int)lv_sqrt32(x * x + y * y), MOTION_LIMIT));
        set_text(motion_label, text);
    }
    if (visible == lv_obj_has_flag(motion_label, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_update_flag(motion_label, LV_OBJ_FLAG_HIDDEN, !visible);
        lv_obj_update_flag(motion_arrow, LV_OBJ_FLAG_HIDDEN, !visible);
    }
}

static void update_motion_axes(void) {
    for (int axis = 0; axis < ARRAY_SIZE(motion_axis_labels); axis++) {
        char text[8];
        snprintk(text, sizeof(text), "%d", motion_shown[axis]);
        set_text(motion_axis_labels[axis], text);
    }
}

static void update_status_page(void) {
    char text[64];
    struct zmk_endpoint_instance endpoint = zmk_endpoint_get_selected();

    switch (endpoint.transport) {
    case ZMK_TRANSPORT_USB:
        set_text(host_label, "USB");
        break;
    case ZMK_TRANSPORT_BLE:
        snprintk(text, sizeof(text), "BT %d", endpoint.ble.profile_index + 1);
        set_text(host_label, text);
        break;
    default:
        snprintk(text, sizeof(text), "BT %u %s", (uint8_t)(zmk_ble_active_profile_index() + 1),
                 zmk_ble_active_profile_is_open() ? "OPEN" : "OFF");
        set_text(host_label, text);
        break;
    }

    update_halves();

    zmk_keymap_layer_index_t layer = zmk_keymap_highest_layer_active();
    const char *name = zmk_keymap_layer_name(zmk_keymap_layer_index_to_id(layer));
    snprintk(text, sizeof(text), "%u %s", (unsigned int)layer, name ? name : "");
    set_text(layer_label, text);

    char modifiers[24];
    char key[16];
    dongle_key_display_text(modifiers, sizeof(modifiers), key, sizeof(key));
    set_text(layout_label, dongle_display_layout_us() ? "US" : "JIS");
    set_text(modifiers_label, modifiers);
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

static void update_scale(lv_obj_t *label, const struct device *processor) {
    struct zmk_input_processor_runtime_config config;
    if (zmk_input_processor_runtime_get_config(processor, NULL, &config) || !config.scale_divisor) {
        set_text(label, "--");
        return;
    }

    uint64_t scale =
        ((uint64_t)config.scale_multiplier * 100 + config.scale_divisor / 2) / config.scale_divisor;
    char text[12];
    if (scale >= 100000) {
        set_text(label, "999x+");
        return;
    }
    if (scale >= 10000) {
        snprintk(text, sizeof(text), "%ux", (unsigned int)((scale + 50) / 100));
    } else {
        snprintk(text, sizeof(text), "%u.%02ux", (unsigned int)scale / 100,
                 (unsigned int)scale % 100);
    }
    set_text(label, text);
}

static void update_scroll_layers(void) {
    uint32_t layers = zmk_trackball_scroll_layers(scroll_processor, false);
    char text[32] = "";
    size_t used = 0;
    for (int index = 0; index < ZMK_KEYMAP_LAYERS_LEN; index++) {
        zmk_keymap_layer_id_t id = zmk_keymap_layer_index_to_id(index);
        if (id >= 32 || !(layers & BIT(id))) {
            continue;
        }
        int length = snprintk(text + used, sizeof(text) - used, "%s%d", used ? " " : "", index);
        if (length < 0 || (size_t)length >= sizeof(text) - used) {
            snprintk(text, sizeof(text), "%u enabled", (unsigned int)POPCOUNT(layers));
            break;
        }
        used += length;
    }
    set_text(scroll_layers_label, text[0] ? text : "None");
}

static void update_sensor_settings(bool page_opened) {
    static uint32_t request_id;
    static int64_t next_request;
    static int64_t received_at;
    static struct display_sensor_settings sensor;

    int64_t now = k_uptime_get();
    uint32_t connected = connected_slots();
    if (page_opened) {
        sensor.cpi = 0;
        request_id++;
        next_request = now;
    }
    if (display_sensor_settings_receive(request_id, &sensor)) {
        received_at = now;
    }
    if (connected && now >= next_request) {
        display_sensor_settings_request(++request_id);
        next_request = now + SENSOR_REFRESH_MS;
    }

    if (!sensor.cpi || sensor.source >= SPLIT_SLOT_COUNT || !(connected & BIT(sensor.source)) ||
        now - received_at >= SENSOR_EXPIRY_MS) {
        sensor.cpi = 0;
        set_text(cpi_label, "--");
        set_text(report_interval_label, "--");
        return;
    }

    char text[16];
    snprintk(text, sizeof(text), "%u", (unsigned int)sensor.cpi);
    set_text(cpi_label, text);
    snprintk(text, sizeof(text), "%u ms", (unsigned int)sensor.report_ms);
    set_text(report_interval_label, text);
}

static void update_board_sensors(void) {
    struct dongle_board_readings readings;
    dongle_board_sensors_read(&readings);

    char text[16];
    for (int axis = 0; axis < 3; axis++) {
        if (readings.motion_valid) {
            int mg = readings.acceleration_mg[axis];
            unsigned int tenths = ((mg < 0 ? -mg : mg) + 50) / 100;
            snprintk(text, sizeof(text), "%s%u.%u", mg < 0 && tenths ? "-" : "", tenths / 10,
                     tenths % 10);
            set_text(accel_labels[axis], text);
            snprintk(text, sizeof(text), "%d", readings.angular_rate_dps[axis]);
            set_text(gyro_labels[axis], text);
        } else {
            set_text(accel_labels[axis], "--");
            set_text(gyro_labels[axis], "--");
        }
    }
    lv_bar_set_value(mic_meter, readings.mic_level, LV_ANIM_OFF);
    if (readings.mic_valid) {
        snprintk(text, sizeof(text), "Peak %u", (unsigned int)readings.mic_peak);
        set_text(mic_peak_label, text);
    } else {
        set_text(mic_peak_label, "Peak --");
    }
}

static enum display_page step_page(enum display_page page, int step) {
    return page < PAGE_COUNT ? (page + PAGE_COUNT + step) % PAGE_COUNT : PAGE_STATUS;
}

static void update_screen(lv_timer_t *timer) {
    ARG_UNUSED(timer);
    const int64_t now = k_uptime_get();
    const bool was_lit = backlight_on;
    update_motion(now);
    bool page_pressed = atomic_set(&page_presses, 0) & 1;
    bool layout_pressed = atomic_set(&layout_presses, 0) & 1;
    bool backlight_pressed = atomic_set(&backlight_presses, 0) & 1;
    unsigned int brightness_steps = atomic_set(&brightness_presses, 0);
    bool button_pressed = page_pressed || layout_pressed || backlight_pressed || brightness_steps;

    if (splash_page) {
        if (now < splash_end && !button_pressed) {
            return;
        }
        lv_obj_delete(splash_page);
        splash_page = NULL;
        show_page(PAGE_STATUS);
        page_pressed = false;
        last_activity = now;
        if (!switched_on && !button_pressed) {
            set_lit(false);
        }
    }

    if (button_pressed) {
        last_activity = now;
    }
    if (atomic_set(&activity, 0) && switched_on) {
        last_activity = now;
        set_lit(true);
    }

    enum display_page next_page = current_page;
    uint32_t command;
    while (k_msgq_get(&display_commands, &command, K_NO_WAIT) == 0) {
        switch (command) {
        case IPS_TOG:
            /* The key itself may have just ended an automatic turn-off. */
            switch_display(!was_lit);
            break;
        case IPS_ON:
            switch_display(true);
            break;
        case IPS_OFF:
            switch_display(false);
            break;
        case IPS_NEXT:
        case IPS_PREV:
            /* Like KEY1, a key pressed in the dark only lights the page that was shown. */
            if (was_lit) {
                next_page = step_page(next_page, command == IPS_NEXT ? 1 : -1);
            }
            break;
        case IPS_STATUS:
            next_page = PAGE_STATUS;
            break;
        case IPS_BALL:
            next_page = PAGE_TRACKBALL;
            break;
        case IPS_SENSOR:
            next_page = PAGE_SENSORS;
            break;
        case IPS_LOGO:
            next_page = PAGE_LOGO;
            break;
        case IPS_BRI:
            brightness_steps++;
            break;
        default:
            break;
        }
        last_activity = now;
        /* The other commands light the display without changing the user's choice. */
        if (command != IPS_TOG && command != IPS_ON && command != IPS_OFF) {
            set_lit(true);
        }
    }

    if (brightness_steps) {
        uint8_t step = (brightness_index + brightness_steps) % ARRAY_SIZE(brightness_levels);
        set_lit(true);
        if (backlight_set(brightness_levels[step]) == 0) {
            brightness_index = step;
            int err = settings_save_one("rokibo_backlight/step", &step, sizeof(step));
            if (err) {
                LOG_WRN("Unable to save backlight brightness: %d", err);
            }
            char text[12];
            snprintk(text, sizeof(text), "BL %u%%", (unsigned int)brightness_levels[step]);
            set_text(brightness_notice, text);
            brightness_notice_end = now + BRIGHTNESS_NOTICE_MS;
            lv_obj_move_foreground(brightness_notice);
            lv_obj_remove_flag(brightness_notice, LV_OBJ_FLAG_HIDDEN);
        }
    } else if (backlight_pressed) {
        switch_display(!was_lit);
    } else if (page_pressed || layout_pressed) {
        set_lit(true);
    }
    const int32_t auto_off = dongle_display_auto_off_ms();
    if (auto_off > 0 && now - last_activity >= auto_off) {
        set_lit(false);
    }
    if (!backlight_on || now >= brightness_notice_end) {
        lv_obj_add_flag(brightness_notice, LV_OBJ_FLAG_HIDDEN);
    }
    if (!backlight_on) {
        if (was_lit && current_page == PAGE_SENSORS) {
            dongle_board_sensors_stop();
        }
        return;
    }

    if (layout_pressed) {
        dongle_display_toggle_layout();
        next_page = PAGE_STATUS;
    } else if (page_pressed && was_lit) {
        next_page = step_page(current_page, 1);
    }
    bool page_changed = next_page != current_page;
    if (page_changed) {
        if (current_page == PAGE_SENSORS) {
            dongle_board_sensors_stop();
        }
        show_page(next_page);
    }
    switch (current_page) {
    case PAGE_TRACKBALL:
        update_scale(cursor_scale_label, mouse_processor);
        update_scale(scroll_scale_label, scroll_processor);
        update_scroll_layers();
        update_motion_axes();
        update_sensor_settings(page_changed || !was_lit);
        break;
    case PAGE_SENSORS:
        update_board_sensors();
        break;
    case PAGE_LOGO:
        break;
    default:
        update_status_page();
        break;
    }
}

static lv_obj_t *make_box(lv_obj_t *parent, int x, int y, int width, int height, uint32_t color) {
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_pos(box, x, y);
    lv_obj_set_size(box, width, height);
    lv_obj_set_style_bg_color(box, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    return box;
}

static void make_rule(lv_obj_t *parent, int x, int y, int width, int height) {
    make_box(parent, x, y, width, height, COLOR_GRID);
}

/* A label centered vertically in a table cell. */
static lv_obj_t *make_cell(lv_obj_t *parent, int x, int y, int width, int height,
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

static lv_obj_t *make_meter(lv_obj_t *parent, int x, int y, int width, int height, int maximum) {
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

#define SMALL (&lv_font_montserrat_10)
#define NORMAL (&lv_font_montserrat_12)
#define ALIGN_LEFT LV_TEXT_ALIGN_LEFT
#define ALIGN_CENTER LV_TEXT_ALIGN_CENTER
#define ALIGN_RIGHT LV_TEXT_ALIGN_RIGHT

/* Status table columns: side, battery, signal strength and disconnections. */
#define BATTERY_X 15
#define SIGNAL_X 75
#define DROP_X 127
#define HEADER_HEIGHT 18
#define HEADING_Y HEADER_HEIGHT
#define HEADING_HEIGHT 11
#define ROW_HEIGHT 17
#define ROW_Y(row) (HEADING_Y + HEADING_HEIGHT + (row) * ROW_HEIGHT)
#define FOOTER_Y ROW_Y(SPLIT_SLOT_COUNT)
#define FOOTER_HEIGHT (SCREEN_HEIGHT - FOOTER_Y)

static void make_half_row(lv_obj_t *page, int index) {
    struct half_row *row = &half_rows[index];
    int y = ROW_Y(index);
    make_rule(page, 0, y, SCREEN_WIDTH, 1);
    y++;
    int height = ROW_HEIGHT - 1;

    row->side = make_cell(page, 0, y, BATTERY_X, height, NORMAL, ALIGN_CENTER, COLOR_ACCENT, "");
    row->battery_bar = make_meter(page, BATTERY_X + 4, y + 4, 22, 8, 100);
    row->battery = make_cell(page, BATTERY_X + 27, y, SIGNAL_X - BATTERY_X - 29, height, NORMAL,
                             ALIGN_RIGHT, COLOR_HEADING, "");
    for (int i = 0; i < SIGNAL_BARS; i++) {
        int bar_height = 3 + i * 3;
        row->signal_bars[i] =
            make_box(page, SIGNAL_X + 4 + i * 5, y + 14 - bar_height, 4, bar_height, COLOR_TRACK);
    }
    row->rssi = make_cell(page, SIGNAL_X + 24, y, DROP_X - SIGNAL_X - 26, height, NORMAL,
                          ALIGN_RIGHT, COLOR_HEADING, "");
    row->drops = make_cell(page, DROP_X + 1, y, SCREEN_WIDTH - DROP_X - 1, height, NORMAL,
                           ALIGN_CENTER, COLOR_VALUE, "");
    row->battery_shown = row->rssi_shown = INT_MAX;
}

static void make_status_page(lv_obj_t *page) {
    make_box(page, 0, 0, SCREEN_WIDTH, HEADER_HEIGHT, COLOR_BRAND_BACKGROUND);
    lv_obj_t *brand = lv_image_create(page);
    lv_image_set_src(brand, &rokibo_header);
    lv_obj_set_pos(brand, 2, 0);
    host_label = make_cell(page, 76, 0, 56, HEADER_HEIGHT, SMALL, ALIGN_RIGHT, COLOR_BRAND, "");
    make_rule(page, 135, 3, 1, HEADER_HEIGHT - 6);
    layout_label = make_cell(page, 137, 0, 22, HEADER_HEIGHT, SMALL, ALIGN_CENTER, COLOR_BRAND, "");

    make_cell(page, BATTERY_X, HEADING_Y, SIGNAL_X - BATTERY_X, HEADING_HEIGHT, SMALL, ALIGN_CENTER,
              COLOR_HEADING, "BAT");
    make_cell(page, SIGNAL_X, HEADING_Y, DROP_X - SIGNAL_X, HEADING_HEIGHT, SMALL, ALIGN_CENTER,
              COLOR_HEADING, "RSSI");
    make_cell(page, DROP_X + 1, HEADING_Y, SCREEN_WIDTH - DROP_X - 1, HEADING_HEIGHT, SMALL,
              ALIGN_CENTER, COLOR_HEADING, "DROP");
    for (int row = 0; row < SPLIT_SLOT_COUNT; row++) {
        make_half_row(page, row);
    }
    static const uint8_t columns[] = {BATTERY_X, SIGNAL_X, DROP_X};
    for (size_t i = 0; i < ARRAY_SIZE(columns); i++) {
        make_rule(page, columns[i], HEADING_Y, 1, FOOTER_Y - HEADING_Y);
    }

    make_rule(page, 0, FOOTER_Y, SCREEN_WIDTH, 1);
    make_rule(page, 64, FOOTER_Y, 1, FOOTER_HEIGHT);
    make_rule(page, 112, FOOTER_Y, 1, FOOTER_HEIGHT);
    layer_label = make_cell(page, 3, FOOTER_Y + 1, 60, FOOTER_HEIGHT - 1, SMALL, ALIGN_LEFT,
                            COLOR_HEADING, "");
    lv_label_set_long_mode(layer_label, LV_LABEL_LONG_MODE_DOTS);
    modifiers_label = make_cell(page, 65, FOOTER_Y + 1, 47, FOOTER_HEIGHT - 1, SMALL, ALIGN_CENTER,
                                COLOR_HEADING, "");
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
    motion_label = make_cell(page, 129, FOOTER_Y + 1, 29, FOOTER_HEIGHT - 1, SMALL, ALIGN_RIGHT,
                             COLOR_VALUE, "");
    lv_obj_add_flag(motion_label, LV_OBJ_FLAG_HIDDEN);
}

static void make_title(lv_obj_t *page, const char *title) {
    make_box(page, 0, 0, SCREEN_WIDTH, HEADER_HEIGHT, COLOR_BRAND_BACKGROUND);
    make_cell(page, 0, 0, SCREEN_WIDTH, HEADER_HEIGHT, NORMAL, ALIGN_CENTER, COLOR_BRAND, title);
}

/* The settings page has three rows of settings and a lower one for the movement. */
#define SETTING_HEIGHT 16
#define SETTING_Y(row) (HEADER_HEIGHT + (row) * SETTING_HEIGHT)
#define MOTION_Y SETTING_Y(3)

static lv_obj_t *make_setting(lv_obj_t *page, int x, int y, int width, const char *title) {
    const int height = SETTING_HEIGHT - 1;
    make_cell(page, x + 4, y, 40, height, SMALL, ALIGN_LEFT, COLOR_HEADING, title);
    return make_cell(page, x + 38, y, width - 42, height, NORMAL, ALIGN_RIGHT, COLOR_VALUE, "--");
}

static void make_settings_page(lv_obj_t *page) {
    static const char *const axes[] = {"X", "Y"};
    const int half = SCREEN_WIDTH / 2;
    make_title(page, "TRACKBALL");
    cpi_label = make_setting(page, 0, SETTING_Y(0), half, "CPI");
    report_interval_label = make_setting(page, half, SETTING_Y(0), half, "Min");
    cursor_scale_label = make_setting(page, 0, SETTING_Y(1), half, "Move");
    scroll_scale_label = make_setting(page, half, SETTING_Y(1), half, "Scroll");
    make_cell(page, 4, SETTING_Y(2), 66, SETTING_HEIGHT - 1, SMALL, ALIGN_LEFT, COLOR_HEADING,
              "Scroll layers");
    scroll_layers_label = make_cell(page, 72, SETTING_Y(2), 84, SETTING_HEIGHT - 1, NORMAL,
                                    ALIGN_RIGHT, COLOR_VALUE, "--");
    for (int axis = 0; axis < ARRAY_SIZE(axes); axis++) {
        int x = axis * half;
        make_cell(page, x + 4, MOTION_Y, 12, SCREEN_HEIGHT - MOTION_Y, SMALL, ALIGN_LEFT,
                  COLOR_HEADING, axes[axis]);
        motion_axis_labels[axis] = make_cell(page, x + 20, MOTION_Y, half - 24,
                                             SCREEN_HEIGHT - MOTION_Y, SMALL, ALIGN_RIGHT,
                                             COLOR_GOOD, "0");
    }
    for (int row = 1; row <= 3; row++) {
        make_rule(page, 0, SETTING_Y(row) - 1, SCREEN_WIDTH, 1);
    }
    make_rule(page, half, HEADER_HEIGHT, 1, SETTING_Y(2) - 1 - HEADER_HEIGHT);
    make_rule(page, half, MOTION_Y, 1, SCREEN_HEIGHT - MOTION_Y);
}

static void make_sensor_page(lv_obj_t *page) {
    static const char *const axes[] = {"X", "Y", "Z"};
    const int first = 46;
    const int width = 38;
    make_cell(page, 3, 0, first, 15, SMALL, ALIGN_LEFT, COLOR_FAIR, "MOTION");
    make_rule(page, 0, 15, SCREEN_WIDTH, 1);
    make_cell(page, 3, 16, first, 17, SMALL, ALIGN_LEFT, COLOR_HEADING, "ACC g");
    make_rule(page, 0, 33, SCREEN_WIDTH, 1);
    make_cell(page, 3, 34, first, 17, SMALL, ALIGN_LEFT, COLOR_HEADING, "GYR d/s");
    make_rule(page, 0, 51, SCREEN_WIDTH, 1);
    for (int axis = 0; axis < ARRAY_SIZE(axes); axis++) {
        int x = first + axis * width;
        make_rule(page, x, 0, 1, 51);
        make_cell(page, x + 1, 0, width - 1, 15, SMALL, ALIGN_CENTER, COLOR_FAIR, axes[axis]);
        accel_labels[axis] =
            make_cell(page, x + 1, 16, width - 1, 17, NORMAL, ALIGN_CENTER, COLOR_VALUE, "--");
        gyro_labels[axis] =
            make_cell(page, x + 1, 34, width - 1, 17, NORMAL, ALIGN_CENTER, COLOR_VALUE, "--");
    }

    make_cell(page, 3, 52, 40, 14, SMALL, ALIGN_LEFT, COLOR_GOOD, "MIC");
    mic_peak_label = make_cell(page, 76, 52, 80, 14, SMALL, ALIGN_RIGHT, COLOR_HEADING, "Peak --");
    mic_meter = make_meter(page, 4, 67, SCREEN_WIDTH - 8, 9, DONGLE_MIC_STEPS);
}

static void make_logo_page(lv_obj_t *page) {
    lv_obj_t *logo = lv_image_create(page);
    lv_image_set_src(logo, &rokibo_logo);
    lv_obj_center(logo);
}

static lv_obj_t *make_page(lv_obj_t *screen) {
    lv_obj_t *page = lv_obj_create(screen);
    lv_obj_remove_style_all(page);
    lv_obj_set_size(page, lv_pct(100), lv_pct(100));
    lv_obj_remove_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    return page;
}

static void show_page(enum display_page page) {
    if (active_page) {
        lv_obj_delete(active_page);
    }
    current_page = page;
    active_page = make_page(display_root);
    switch (page) {
    case PAGE_TRACKBALL:
        make_settings_page(active_page);
        break;
    case PAGE_SENSORS:
        make_sensor_page(active_page);
        break;
    case PAGE_LOGO:
        make_logo_page(active_page);
        break;
    default:
        make_status_page(active_page);
        break;
    }
    if (!lv_obj_has_flag(brightness_notice, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_move_foreground(brightness_notice);
    }
}

lv_obj_t *zmk_display_status_screen(void) {
    if (!lv_display_get_default()) {
        return NULL;
    }
    backlight_set(brightness_levels[brightness_index]);

    display_root = lv_obj_create(NULL);
    /* Without an LVGL theme the screen is transparent and stale render buffers show through. */
    lv_obj_set_style_bg_color(display_root, lv_color_hex(COLOR_BACKGROUND), 0);
    lv_obj_set_style_bg_opa(display_root, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(display_root, 0, 0);
    lv_obj_remove_flag(display_root, LV_OBJ_FLAG_SCROLLABLE);

    splash_page = make_page(display_root);
    make_logo_page(splash_page);

    brightness_notice = lv_label_create(display_root);
    lv_obj_set_size(brightness_notice, 80, 28);
    lv_obj_set_style_text_align(brightness_notice, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(brightness_notice, lv_color_hex(COLOR_VALUE), 0);
    lv_obj_set_style_bg_color(brightness_notice, lv_color_hex(COLOR_TRACK), 0);
    lv_obj_set_style_bg_opa(brightness_notice, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(brightness_notice, 4, 0);
    lv_obj_set_style_pad_top(brightness_notice, 6, 0);
    lv_obj_center(brightness_notice);
    lv_obj_add_flag(brightness_notice, LV_OBJ_FLAG_HIDDEN);

    const int32_t logo_ms = dongle_display_logo_ms();
    splash_end = k_uptime_get() + logo_ms;
    lv_timer_t *timer = lv_timer_create(update_screen, 100, NULL);
    if (logo_ms == 0) {
        /* Replace the logo before the first frame is drawn. */
        lv_timer_ready(timer);
    }
    return display_root;
}
