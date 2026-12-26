#include <errno.h>
#include <string.h>

#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/util.h>

#include <cormoran/zmk/custom_settings.h>
#include <zmk/event_manager.h>
#include <zmk/studio/custom.h>
#include <zmk/workqueue.h>

#include "dongle_display_settings.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#define SUBSYSTEM_ID "rokibo__display"

/* Custom Settings addresses its values by Studio subsystem, so this one has to exist even though
 * it answers no requests of its own. Studio also uses it to detect the display. */
static struct zmk_rpc_custom_subsystem_meta display_meta = {
    ZMK_RPC_CUSTOM_SUBSYSTEM_UI_URLS(),
    .security = ZMK_STUDIO_RPC_HANDLER_UNSECURED,
};

static bool display_handle_request(const zmk_custom_CallRequest *request, pb_callback_t *response) {
    ARG_UNUSED(request);
    ARG_UNUSED(response);
    return false;
}

ZMK_RPC_CUSTOM_SUBSYSTEM(rokibo__display, &display_meta, display_handle_request);

#define DEFINE_INT(name, key, default_value, min, max)                                             \
    ZMK_CUSTOM_SETTING_DEFINE(                                                                     \
        name, SUBSYSTEM_ID, key, ZMK_CUSTOM_SETTING_VALUE_TYPE_INT32,                              \
        ZMK_CUSTOM_SETTING_VALUE_INT32(default_value),                                             \
        ZMK_CUSTOM_SETTING_CONFIDENTIALITY_RPC_PUBLIC, ZMK_CUSTOM_SETTING_PERMISSION_UNSECURE,     \
        ZMK_CUSTOM_SETTING_PERMISSION_SECURE, ZMK_CUSTOM_SETTING_RANGE_INT32(min, max))

DEFINE_INT(display_auto_off, "auto_off_seconds", CONFIG_ROKIBO_DISPLAY_AUTO_OFF_SECONDS, 0, 86400);
DEFINE_INT(display_logo, "logo_ms", CONFIG_ROKIBO_DISPLAY_LOGO_MS, 0, 60000);
DEFINE_INT(display_battery_low, "battery_low", CONFIG_ROKIBO_DISPLAY_BATTERY_LOW, 1, 100);
DEFINE_INT(display_battery_good, "battery_good", CONFIG_ROKIBO_DISPLAY_BATTERY_GOOD, 1, 100);
ZMK_CUSTOM_SETTING_DEFINE(
    display_layout_us, SUBSYSTEM_ID, "layout_us", ZMK_CUSTOM_SETTING_VALUE_TYPE_BOOL,
    ZMK_CUSTOM_SETTING_VALUE_BOOL(IS_ENABLED(CONFIG_ROKIBO_DISPLAY_DEFAULT_LAYOUT_US)),
    ZMK_CUSTOM_SETTING_CONFIDENTIALITY_RPC_PUBLIC, ZMK_CUSTOM_SETTING_PERMISSION_UNSECURE,
    ZMK_CUSTOM_SETTING_PERMISSION_SECURE, ZMK_CUSTOM_SETTING_NO_CONSTRAINT);

/* The display reads these on every update, so keep copies instead of locking the settings. */
static atomic_t auto_off_seconds = ATOMIC_INIT(CONFIG_ROKIBO_DISPLAY_AUTO_OFF_SECONDS);
static atomic_t logo_ms = ATOMIC_INIT(CONFIG_ROKIBO_DISPLAY_LOGO_MS);
static atomic_t battery_low = ATOMIC_INIT(CONFIG_ROKIBO_DISPLAY_BATTERY_LOW);
static atomic_t battery_good = ATOMIC_INIT(CONFIG_ROKIBO_DISPLAY_BATTERY_GOOD);
static atomic_t layout_us = ATOMIC_INIT(IS_ENABLED(CONFIG_ROKIBO_DISPLAY_DEFAULT_LAYOUT_US));

/* Older firmware saved the layout chosen with KEY1 here: 0 for JIS and 1 for US. */
#define LEGACY_LAYOUT_KEY "rokibo_ips/layout"
static atomic_t legacy_layout = ATOMIC_INIT(-1);

static int legacy_layout_load(const char *name, size_t len, settings_read_cb read_cb,
                              void *cb_arg) {
    if (strcmp(name, "layout") != 0) {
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
    if (bytes == sizeof(stored) && stored <= 1) {
        atomic_set(&legacy_layout, stored);
    }
    return 0;
}

SETTINGS_STATIC_HANDLER_DEFINE(rokibo_key_display, "rokibo_ips", NULL, legacy_layout_load, NULL,
                               NULL);

static void save_layout(struct k_work *work) {
    ARG_UNUSED(work);
    int err = zmk_custom_setting_set_bool(&display_layout_us, atomic_get(&layout_us),
                                          ZMK_CUSTOM_SETTING_WRITE_MODE_PERSIST);
    if (err) {
        LOG_WRN("Unable to save key display layout: %d", err);
        return;
    }
    if (atomic_get(&legacy_layout) >= 0) {
        err = settings_delete(LEGACY_LAYOUT_KEY);
        if (err) {
            LOG_WRN("Unable to delete the old key display layout: %d", err);
            return;
        }
        atomic_set(&legacy_layout, -1);
    }
}

/* Writing flash and notifying Studio need more time and stack than the display queue has spare. */
static K_WORK_DEFINE(save_layout_work, save_layout);

static void load_int(const struct zmk_custom_setting *setting, atomic_t *copy) {
    int32_t value;
    if (zmk_custom_setting_get_int32(setting, &value) == 0) {
        atomic_set(copy, value);
    }
}

static void load_settings(void) {
    load_int(&display_auto_off, &auto_off_seconds);
    load_int(&display_logo, &logo_ms);
    load_int(&display_battery_low, &battery_low);
    load_int(&display_battery_good, &battery_good);
}

static void load_layout(void) {
    bool us;
    if (zmk_custom_setting_get_bool(&display_layout_us, &us) == 0) {
        atomic_set(&layout_us, us);
    }
}

static int settings_listener(const zmk_event_t *event) {
    if (as_zmk_custom_settings_initialized(event)) {
        load_settings();
        load_layout();
        atomic_val_t legacy = atomic_get(&legacy_layout);
        if (legacy >= 0) {
            atomic_set(&layout_us, legacy);
            k_work_submit_to_queue(zmk_workqueue_lowprio_work_q(), &save_layout_work);
        }
        return ZMK_EV_EVENT_BUBBLE;
    }

    const struct zmk_custom_setting_changed *changed = as_zmk_custom_setting_changed(event);
    if (changed && changed->setting &&
        strcmp(changed->setting->custom_subsystem_id, SUBSYSTEM_ID) == 0) {
        load_settings();
        /* Other changes must not undo a layout switch that is still waiting to be saved. */
        if (changed->setting == &display_layout_us) {
            load_layout();
        }
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(rokibo_display_settings, settings_listener);
ZMK_SUBSCRIPTION(rokibo_display_settings, zmk_custom_settings_initialized);
ZMK_SUBSCRIPTION(rokibo_display_settings, zmk_custom_setting_changed);

int32_t dongle_display_auto_off_ms(void) { return atomic_get(&auto_off_seconds) * MSEC_PER_SEC; }

int32_t dongle_display_logo_ms(void) { return atomic_get(&logo_ms); }

int dongle_display_battery_low(void) { return atomic_get(&battery_low); }

/* The two limits are written one at a time, so they can be in the wrong order. */
int dongle_display_battery_good(void) {
    return MAX(atomic_get(&battery_good), atomic_get(&battery_low));
}

bool dongle_display_layout_us(void) { return atomic_get(&layout_us); }

void dongle_display_toggle_layout(void) {
    atomic_xor(&layout_us, 1);
    k_work_submit_to_queue(zmk_workqueue_lowprio_work_q(), &save_layout_work);
}
