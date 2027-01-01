#include <errno.h>
#include <stdio.h>
#include <string.h>

#include <pb_decode.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/crc.h>
#include <zephyr/sys/util.h>

#include <cormoran/zmk/custom_settings.h>
#include <zmk/event_manager.h>
#include <zmk/studio/core.h>
#include <zmk/studio/custom.h>
#include <zmk/workqueue.h>

#include <rokibo/display/display.pb.h>

#include "settings.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#define SUBSYSTEM_ID "rokibo__display"

static bool display_handle_request(const zmk_custom_CallRequest *request,
                                   pb_callback_t *encode_response);

/* Reading works while Studio is locked. The handler checks the lock for changes. */
static struct zmk_rpc_custom_subsystem_meta display_meta = {
    ZMK_RPC_CUSTOM_SUBSYSTEM_UI_URLS(),
    .security = ZMK_STUDIO_RPC_HANDLER_UNSECURED,
};

ZMK_RPC_CUSTOM_SUBSYSTEM(rokibo__display, &display_meta, display_handle_request);
ZMK_RPC_CUSTOM_SUBSYSTEM_RESPONSE_BUFFER(rokibo__display, rokibo_display_Response);

BUILD_ASSERT(rokibo_display_Request_size <=
                 CONFIG_ZMK_STUDIO_RPC_CUSTOM_SUBSYSTEM_REQUEST_PAYLOAD_MAX_BYTES,
             "The largest request must fit the Studio custom request payload");

#define API_VERSION 1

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

/* Whether the layout chosen with KEY1 could not be saved. */
static atomic_t layout_save_failed = ATOMIC_INIT(false);

static void save_layout(struct k_work *work) {
    ARG_UNUSED(work);
    int err = zmk_custom_setting_set_bool(&display_layout_us, atomic_get(&layout_us),
                                          ZMK_CUSTOM_SETTING_WRITE_MODE_PERSIST);
    atomic_set(&layout_save_failed, err != 0);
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

/* The RPC of Custom Settings writes the two limits one at a time, so they can be in the wrong
 * order. */
int dongle_display_battery_good(void) {
    return MAX(atomic_get(&battery_good), atomic_get(&battery_low));
}

bool dongle_display_layout_us(void) { return atomic_get(&layout_us); }

void dongle_display_toggle_layout(void) {
    atomic_xor(&layout_us, 1);
    k_work_submit_to_queue(zmk_workqueue_lowprio_work_q(), &save_layout_work);
}

enum {
    AUTO_OFF_SECONDS,
    LOGO_MS,
    BATTERY_LOW,
    BATTERY_GOOD,
    LAYOUT_US,
    SETTING_COUNT,
};

static const struct zmk_custom_setting *const settings[SETTING_COUNT] = {
    [AUTO_OFF_SECONDS] = &display_auto_off, [LOGO_MS] = &display_logo,
    [BATTERY_LOW] = &display_battery_low,   [BATTERY_GOOD] = &display_battery_good,
    [LAYOUT_US] = &display_layout_us,
};

static void set_error(rokibo_display_Response *resp, rokibo_display_ErrorCode code,
                      const char *message) {
    resp->which_response_type = rokibo_display_Response_error_tag;
    resp->response_type.error = (rokibo_display_ErrorResponse){.code = code};
    snprintf(resp->response_type.error.message, sizeof(resp->response_type.error.message), "%s",
             message);
}

static struct zmk_custom_setting_value to_setting_value(size_t index, uint32_t value) {
    if (index == LAYOUT_US) {
        return (struct zmk_custom_setting_value)ZMK_CUSTOM_SETTING_VALUE_BOOL(value != 0);
    }
    return (struct zmk_custom_setting_value)ZMK_CUSTOM_SETTING_VALUE_INT32((int32_t)value);
}

static int read_values(bool defaults, uint32_t values[SETTING_COUNT]) {
    for (size_t i = 0; i < SETTING_COUNT; i++) {
        struct zmk_custom_setting_value value;
        int ret = defaults ? zmk_custom_setting_read_default(settings[i], &value)
                           : zmk_custom_setting_read(settings[i], &value);
        if (ret < 0) {
            return ret;
        }
        values[i] = value.type == ZMK_CUSTOM_SETTING_VALUE_TYPE_BOOL ? value.bool_value
                                                                     : (uint32_t)value.int32_value;
    }
    return 0;
}

static rokibo_display_Settings to_pb(const uint32_t values[SETTING_COUNT]) {
#define FIELD(name, index) .has_##name = true, .name = values[index]
    return (rokibo_display_Settings){
        FIELD(auto_off_seconds, AUTO_OFF_SECONDS),
        FIELD(logo_ms, LOGO_MS),
        FIELD(battery_low, BATTERY_LOW),
        FIELD(battery_good, BATTERY_GOOD),
        FIELD(layout_us, LAYOUT_US),
    };
#undef FIELD
}

/* Overwrites the given values. */
static void merge_pb(const rokibo_display_Settings *given, uint32_t values[SETTING_COUNT]) {
#define FIELD(name, index)                                                                         \
    if (given->has_##name) {                                                                       \
        values[index] = given->name;                                                               \
    }
    FIELD(auto_off_seconds, AUTO_OFF_SECONDS)
    FIELD(logo_ms, LOGO_MS)
    FIELD(battery_low, BATTERY_LOW)
    FIELD(battery_good, BATTERY_GOOD)
    FIELD(layout_us, LAYOUT_US)
#undef FIELD
}

static uint32_t revision_of(const uint32_t values[SETTING_COUNT]) {
    uint32_t crc = 0;
    for (size_t i = 0; i < SETTING_COUNT; i++) {
        uint8_t bytes[sizeof(uint32_t)];
        sys_put_le32(values[i], bytes);
        crc = crc32_ieee_update(crc, bytes, sizeof(bytes));
    }
    return crc;
}

static bool describe(rokibo_display_Response *resp) {
    uint32_t values[SETTING_COUNT];
    uint32_t defaults[SETTING_COUNT];
    if (read_values(false, values) < 0 || read_values(true, defaults) < 0) {
        return false;
    }

    resp->which_response_type = rokibo_display_Response_settings_tag;
    rokibo_display_SettingsState *state = &resp->response_type.settings;
    *state = (rokibo_display_SettingsState){
        .api_version = API_VERSION,
        .has_values = true,
        .values = to_pb(values),
        .has_defaults = true,
        .defaults = to_pb(defaults),
        .revision = revision_of(values),
    };
    for (size_t i = 0; i < SETTING_COUNT; i++) {
        state->unsaved |= zmk_custom_setting_has_unsaved_value(settings[i]);
    }
    return true;
}

static int store(size_t index, uint32_t value) {
    const struct zmk_custom_setting_value stored = to_setting_value(index, value);
    int ret =
        zmk_custom_setting_write(settings[index], &stored, ZMK_CUSTOM_SETTING_WRITE_MODE_PERSIST);
    if (ret < 0) {
        /* The write leaves the new value in RAM. */
        zmk_custom_setting_discard(settings[index]);
    }
    return ret;
}

/* Returns ERROR_CODE_UNSPECIFIED on success. */
static rokibo_display_ErrorCode store_all(const uint32_t old[SETTING_COUNT],
                                          const uint32_t new[SETTING_COUNT]) {
    for (size_t i = 0; i < SETTING_COUNT; i++) {
        if (old[i] == new[i] || store(i, new[i]) == 0) {
            continue;
        }
        rokibo_display_ErrorCode code = rokibo_display_ErrorCode_ERROR_CODE_STORAGE_FAILED;
        while (i-- > 0) {
            if (old[i] != new[i] && store(i, old[i]) < 0) {
                code = rokibo_display_ErrorCode_ERROR_CODE_STATE_UNKNOWN;
            }
        }
        return code;
    }
    return rokibo_display_ErrorCode_ERROR_CODE_UNSPECIFIED;
}

/* Finishes saving a layout chosen with KEY1, so that the change is not missed. */
static bool finish_layout_save(void) {
    struct k_work_sync sync;
    k_work_flush(&save_layout_work, &sync);
    if (atomic_get(&layout_save_failed)) {
        k_work_submit_to_queue(zmk_workqueue_lowprio_work_q(), &save_layout_work);
        k_work_flush(&save_layout_work, &sync);
    }
    return !atomic_get(&layout_save_failed);
}

static void handle_apply(const rokibo_display_ApplyRequest *req, rokibo_display_Response *resp) {
    if (!finish_layout_save()) {
        set_error(resp, rokibo_display_ErrorCode_ERROR_CODE_STORAGE_FAILED,
                  "Failed to store the layout chosen with KEY1");
        return;
    }

    uint32_t old[SETTING_COUNT];
    /* This is also the answer if nothing has to change. */
    if (read_values(false, old) < 0 || !describe(resp)) {
        set_error(resp, rokibo_display_ErrorCode_ERROR_CODE_UNSPECIFIED,
                  "Failed to read the settings");
        return;
    }

    uint32_t new[SETTING_COUNT];
    memcpy(new, old, sizeof(new));
    if (req->has_values) {
        merge_pb(&req->values, new);
    }
    for (size_t i = 0; i < SETTING_COUNT; i++) {
        const struct zmk_custom_setting_value value = to_setting_value(i, new[i]);
        if (zmk_custom_setting_validate(settings[i], &value) < 0) {
            set_error(resp, rokibo_display_ErrorCode_ERROR_CODE_INVALID_ARGUMENT,
                      "A value is out of range");
            return;
        }
    }
    /* Limits that were already in the wrong order do not prevent other changes. */
    if (new[BATTERY_GOOD] < new[BATTERY_LOW] && req->has_values &&
        (req->values.has_battery_low || req->values.has_battery_good)) {
        set_error(resp, rokibo_display_ErrorCode_ERROR_CODE_INVALID_ARGUMENT,
                  "battery_good must not be below battery_low");
        return;
    }
    if (resp->response_type.settings.unsaved) {
        set_error(resp, rokibo_display_ErrorCode_ERROR_CODE_UNSAVED_CHANGES,
                  "Save or discard the unsaved changes first");
        return;
    }
    if (req->has_expected_revision &&
        req->expected_revision != resp->response_type.settings.revision) {
        set_error(resp, rokibo_display_ErrorCode_ERROR_CODE_CONFLICT,
                  "The settings changed since they were read");
        return;
    }

    /* The answer has the new values, so clients need no notification for each one. */
    zmk_custom_settings_notify_suppress_begin();
    const rokibo_display_ErrorCode code = store_all(old, new);
    zmk_custom_settings_notify_suppress_end();

    if (code == rokibo_display_ErrorCode_ERROR_CODE_STORAGE_FAILED) {
        set_error(resp, code, "Failed to store the settings");
    } else if (code == rokibo_display_ErrorCode_ERROR_CODE_STATE_UNKNOWN) {
        set_error(resp, code, "Only some of the settings were stored");
    } else if (!describe(resp)) {
        set_error(resp, rokibo_display_ErrorCode_ERROR_CODE_STATE_UNKNOWN,
                  "Failed to read the stored settings");
    }
}

static void handle_discard(rokibo_display_Response *resp) {
    bool failed = false;
    /* A layout that cannot be saved is given up. Custom Settings does not count it as unsaved. */
    const bool layout_failed = !finish_layout_save();
    zmk_custom_settings_notify_suppress_begin();
    for (size_t i = 0; i < SETTING_COUNT; i++) {
        if (zmk_custom_setting_has_unsaved_value(settings[i]) ||
            (i == LAYOUT_US && layout_failed)) {
            failed |= zmk_custom_setting_discard(settings[i]) < 0;
        }
    }
    atomic_set(&layout_save_failed, false);
    zmk_custom_settings_notify_suppress_end();
    if (failed || !describe(resp)) {
        set_error(resp, rokibo_display_ErrorCode_ERROR_CODE_STATE_UNKNOWN,
                  "Failed to read the stored settings");
    }
}

static bool display_handle_request(const zmk_custom_CallRequest *request,
                                   pb_callback_t *encode_response) {
    rokibo_display_Response *resp =
        ZMK_RPC_CUSTOM_SUBSYSTEM_RESPONSE_BUFFER_ALLOCATE(rokibo__display, encode_response);
    rokibo_display_Request req = rokibo_display_Request_init_zero;
    pb_istream_t stream = pb_istream_from_buffer(request->payload.bytes, request->payload.size);

    if (!pb_decode(&stream, rokibo_display_Request_fields, &req)) {
        set_error(resp, rokibo_display_ErrorCode_ERROR_CODE_INVALID_ARGUMENT,
                  "Failed to decode request");
        return true;
    }
    if (req.which_request_type == rokibo_display_Request_get_settings_tag) {
        if (!describe(resp)) {
            set_error(resp, rokibo_display_ErrorCode_ERROR_CODE_UNSPECIFIED,
                      "Failed to read the settings");
        }
        return true;
    }
    if (zmk_studio_core_get_lock_state() != ZMK_STUDIO_CORE_LOCK_STATE_UNLOCKED) {
        set_error(resp, rokibo_display_ErrorCode_ERROR_CODE_LOCKED,
                  "Studio must be unlocked to change the settings");
        return true;
    }

    switch (req.which_request_type) {
    case rokibo_display_Request_apply_tag:
        handle_apply(&req.request_type.apply, resp);
        break;
    case rokibo_display_Request_discard_tag:
        handle_discard(resp);
        break;
    default:
        set_error(resp, rokibo_display_ErrorCode_ERROR_CODE_UNSUPPORTED, "Unsupported request");
    }
    return true;
}
