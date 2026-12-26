#include <string.h>

#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/printk.h>

#include <zmk/display/status_screen.h>
#include <zmk/event_manager.h>
#include <zmk/events/position_state_changed.h>

#include <dt-bindings/rokibo/display.h>

#include "backlight.h"
#include "command.h"
#include "display.h"
#include "widgets.h"

#define DISPLAY_KEYS DEVICE_DT_GET(DT_NODELABEL(ips_keys))
#define DISPLAY_KEY_HOLD_MS 700
#define BRIGHTNESS_NOTICE_MS 1100

static lv_obj_t *display_root;
static lv_obj_t *splash_page;
static int64_t splash_end;
static lv_obj_t *active_page;
static size_t current_page;
static lv_obj_t *brightness_notice;
static int64_t brightness_notice_end;

static atomic_t page_presses;
static atomic_t key1_holds;
static atomic_t backlight_presses;
static atomic_t brightness_presses;
static atomic_t activity;
static int64_t last_activity;
K_MSGQ_DEFINE(display_commands, sizeof(uint32_t), 8, 4);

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
        atomic_t *hold = key2 ? &brightness_presses : &key1_holds;
        atomic_inc(now - down_at[key2] >= DISPLAY_KEY_HOLD_MS ? hold : press);
        down_at[key2] = -1;
    }
}

INPUT_CALLBACK_DEFINE(DISPLAY_KEYS, display_key_pressed, NULL);

static void input_activity(struct input_event *event, void *user_data) {
    ARG_UNUSED(user_data);
    /* The display's own buttons decide for themselves whether to light it. */
    if (event->dev != DISPLAY_KEYS) {
        atomic_set(&activity, 1);
    }
}

INPUT_CALLBACK_DEFINE(NULL, input_activity, NULL);

static int key_activity(const zmk_event_t *event) {
    ARG_UNUSED(event);
    atomic_set(&activity, 1);
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(ips_display_activity, key_activity);
ZMK_SUBSCRIPTION(ips_display_activity, zmk_position_state_changed);

void ips_command(uint32_t command) { k_msgq_put(&display_commands, &command, K_NO_WAIT); }

static void open_page(size_t index) {
    if (active_page) {
        lv_obj_delete(active_page);
    }
    current_page = index;
    active_page = ips_make_page(display_root);
    ips_ui.pages[index].create(active_page);
    if (!lv_obj_has_flag(brightness_notice, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_move_foreground(brightness_notice);
    }
}

static void stop_page(void) {
    if (ips_ui.pages[current_page].stop) {
        ips_ui.pages[current_page].stop();
    }
}

static size_t step_page(size_t page, int step) {
    const size_t count = ips_ui.cycle_count;
    return page < count ? (page + count + step) % count : 0;
}

static size_t find_page(uint32_t command, size_t fallback) {
    for (size_t i = 0; i < ips_ui.page_count; i++) {
        if (ips_ui.pages[i].command == command) {
            return i;
        }
    }
    return fallback;
}

static void show_brightness(int percent, int64_t now) {
    char text[16];
    snprintk(text, sizeof(text), "BL %d%%", percent);
    ips_set_text(brightness_notice, text);
    brightness_notice_end = now + BRIGHTNESS_NOTICE_MS;
    lv_obj_move_foreground(brightness_notice);
    lv_obj_remove_flag(brightness_notice, LV_OBJ_FLAG_HIDDEN);
}

static void update_screen(lv_timer_t *timer) {
    ARG_UNUSED(timer);
    const int64_t now = k_uptime_get();
    const bool was_lit = ips_backlight_lit();
    bool opened = !was_lit;
    ips_ui.tick(now);
    bool page_pressed = atomic_set(&page_presses, 0) & 1;
    bool key1_held = atomic_set(&key1_holds, 0) & 1;
    bool backlight_pressed = atomic_set(&backlight_presses, 0) & 1;
    unsigned int brightness_steps = atomic_set(&brightness_presses, 0);
    bool button_pressed = page_pressed || key1_held || backlight_pressed || brightness_steps;

    if (splash_page) {
        if (now < splash_end && !button_pressed) {
            return;
        }
        lv_obj_delete(splash_page);
        splash_page = NULL;
        open_page(0);
        opened = true;
        page_pressed = false;
        last_activity = now;
        if (!ips_backlight_switched_on() && !button_pressed) {
            ips_backlight_set_lit(false);
        }
    }

    if (button_pressed) {
        last_activity = now;
    }
    if (atomic_set(&activity, 0) && ips_backlight_switched_on()) {
        last_activity = now;
        ips_backlight_set_lit(true);
    }

    size_t next_page = current_page;
    uint32_t command;
    while (k_msgq_get(&display_commands, &command, K_NO_WAIT) == 0) {
        switch (command) {
        case IPS_TOG:
            /* The key itself may have just ended an automatic turn-off. */
            ips_backlight_switch(!was_lit);
            break;
        case IPS_ON:
            ips_backlight_switch(true);
            break;
        case IPS_OFF:
            ips_backlight_switch(false);
            break;
        case IPS_NEXT:
        case IPS_PREV:
            /* Like KEY1, a key pressed in the dark only lights the page that was shown. */
            if (was_lit) {
                next_page = step_page(next_page, command == IPS_NEXT ? 1 : -1);
            }
            break;
        case IPS_BRI:
            brightness_steps++;
            break;
        default:
            next_page = find_page(command, next_page);
            break;
        }
        last_activity = now;
        /* The other commands light the display without changing the user's choice. */
        if (command != IPS_TOG && command != IPS_ON && command != IPS_OFF) {
            ips_backlight_set_lit(true);
        }
    }

    if (brightness_steps) {
        int percent = ips_backlight_step(brightness_steps);
        if (percent >= 0) {
            show_brightness(percent, now);
        }
    } else if (backlight_pressed) {
        ips_backlight_switch(!was_lit);
    } else if (page_pressed || key1_held) {
        ips_backlight_set_lit(true);
    }
    const int32_t auto_off = ips_ui.auto_off_ms();
    if (auto_off > 0 && now - last_activity >= auto_off) {
        ips_backlight_set_lit(false);
    }
    const bool lit = ips_backlight_lit();
    if (!lit || now >= brightness_notice_end) {
        lv_obj_add_flag(brightness_notice, LV_OBJ_FLAG_HIDDEN);
    }
    if (!lit) {
        if (was_lit) {
            stop_page();
        }
        return;
    }

    if (key1_held) {
        ips_ui.key1_held();
        next_page = 0;
    } else if (page_pressed && was_lit) {
        next_page = step_page(current_page, 1);
    }
    if (next_page != current_page) {
        stop_page();
        open_page(next_page);
        opened = true;
    }
    if (ips_ui.pages[current_page].update) {
        ips_ui.pages[current_page].update(opened);
    }
}

lv_obj_t *zmk_display_status_screen(void) {
    if (!lv_display_get_default()) {
        return NULL;
    }
    ips_backlight_start();

    display_root = lv_obj_create(NULL);
    /* Without an LVGL theme the screen is transparent and stale render buffers show through. */
    lv_obj_set_style_bg_color(display_root, lv_color_hex(COLOR_BACKGROUND), 0);
    lv_obj_set_style_bg_opa(display_root, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(display_root, 0, 0);
    lv_obj_remove_flag(display_root, LV_OBJ_FLAG_SCROLLABLE);

    splash_page = ips_make_page(display_root);
    ips_ui.create_splash(splash_page);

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

    const int32_t splash_ms = ips_ui.splash_ms();
    splash_end = k_uptime_get() + splash_ms;
    lv_timer_t *timer = lv_timer_create(update_screen, 100, NULL);
    if (splash_ms == 0) {
        /* Replace the splash before the first frame is drawn. */
        lv_timer_ready(timer);
    }
    return display_root;
}
