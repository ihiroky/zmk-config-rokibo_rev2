/*
 * Runs in a native_sim firmware. Changes the display settings like a Studio client and
 * like KEY1, and checks the values that the display uses.
 */

#include <errno.h>
#include <string.h>

#include <posix_board_if.h>
#include <zephyr/kernel.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/printk.h>

#include <cormoran/zmk/custom_settings.h>
#include <zmk/event_manager.h>
#include <zmk/studio/core.h>
#include <zmk/studio/custom.h>

#include <pb_decode.h>
#include <pb_encode.h>

#include <rokibo/display/display.pb.h>

#include "settings.h"

#define SUBSYSTEM "rokibo__display"
#define PREFIX "custom_settings/" SUBSYSTEM "/"

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printk("display test:%d: failed: %s\n", __LINE__, #cond);                              \
            posix_exit(1);                                                                         \
        }                                                                                          \
    } while (0)

#define LEGACY_LAYOUT "rokibo_ips/layout"

/* Starts with what an earlier session stored, including the layout of older firmware. */
static struct record {
    char name[64];
    int32_t value;
    size_t len; /* 0: deleted */
} stored[12] = {
    {PREFIX "logo_ms", 2000, sizeof(int32_t)},
    {LEGACY_LAYOUT, 1, 1},
};
static int saves;
/* The write that fails, counted from 1, and the number of writes that fail from there. */
static int fail_at, fail_count;

static ssize_t read_record(void *arg, void *data, size_t len) {
    const struct record *record = arg;
    size_t size = MIN(len, record->len);
    memcpy(data, &record->value, size);
    return size;
}

static int load(struct settings_store *store, const struct settings_load_arg *arg) {
    for (size_t i = 0; i < ARRAY_SIZE(stored); i++) {
        if (stored[i].len) {
            settings_call_set_handler(stored[i].name, stored[i].len, read_record, &stored[i], arg);
        }
    }
    return 0;
}

static int save(struct settings_store *store, const char *name, const char *value, size_t len) {
    if (strncmp(name, PREFIX, strlen(PREFIX)) != 0 && strcmp(name, LEGACY_LAYOUT) != 0) {
        return 0;
    }
    saves++;
    if (fail_at && saves >= fail_at && saves < fail_at + fail_count) {
        return -EIO;
    }
    for (size_t i = 0; i < ARRAY_SIZE(stored); i++) {
        if (stored[i].name[0] && strcmp(stored[i].name, name) != 0) {
            continue;
        }
        CHECK(strlen(name) < sizeof(stored[i].name) && len <= sizeof(stored[i].value));
        strcpy(stored[i].name, name);
        memcpy(&stored[i].value, value, len);
        stored[i].len = len;
        return 0;
    }
    return -ENOSPC;
}

int settings_backend_init(void) {
    static const struct settings_store_itf itf = {.csi_load = load, .csi_save = save};
    static struct settings_store store = {.cs_itf = &itf};

    settings_src_register(&store);
    settings_dst_register(&store);
    return 0;
}

static struct zmk_rpc_custom_subsystem *subsystem(const char *identifier, uint8_t *index) {
    *index = 0;
    STRUCT_SECTION_FOREACH(zmk_rpc_custom_subsystem, entry) {
        if (strcmp(entry->identifier, identifier) == 0) {
            return entry;
        }
        (*index)++;
    }
    return NULL;
}

typedef rokibo_display_Request Request;
typedef rokibo_display_Response Response;
typedef rokibo_display_Settings Settings;

/* Sends a request the way Studio does and decodes the answer. */
static Response call(Request req) {
    static uint8_t buffer[512];
    uint8_t index;
    struct zmk_rpc_custom_subsystem *rpc = subsystem(SUBSYSTEM, &index);
    zmk_custom_CallRequest request = {.subsystem_index = index};
    pb_ostream_t out = pb_ostream_from_buffer(request.payload.bytes, sizeof(request.payload.bytes));
    CHECK(pb_encode(&out, rokibo_display_Request_fields, &req));
    request.payload.size = out.bytes_written;

    zmk_custom_CallResponse response = {0};
    CHECK(rpc->handler(&request, &response.payload));
    pb_ostream_t encoded = pb_ostream_from_buffer(buffer, sizeof(buffer));
    const pb_field_iter_t field = {.tag = 1, .type = PB_LTYPE_BYTES};
    CHECK(response.payload.funcs.encode(&encoded, &field, &response.payload.arg));

    /* The payload is a length-delimited field. */
    pb_istream_t in = pb_istream_from_buffer(buffer, encoded.bytes_written);
    pb_wire_type_t wire;
    uint32_t tag;
    bool eof;
    Response resp = rokibo_display_Response_init_zero;
    CHECK(pb_decode_tag(&in, &wire, &tag, &eof) && wire == PB_WT_STRING);
    CHECK(pb_decode_ex(&in, rokibo_display_Response_fields, &resp, PB_DECODE_DELIMITED));
    return resp;
}

static rokibo_display_SettingsState state_of(Response resp) {
    CHECK(resp.which_response_type == rokibo_display_Response_settings_tag);
    CHECK(resp.response_type.settings.api_version == 1);
    return resp.response_type.settings;
}

static rokibo_display_SettingsState get(void) {
    return state_of(call((Request){.which_request_type = rokibo_display_Request_get_settings_tag}));
}

static Request apply_request(Settings values) {
    return (Request){
        .which_request_type = rokibo_display_Request_apply_tag,
        .request_type.apply = {.has_values = true, .values = values},
    };
}

static rokibo_display_ErrorCode error_of(Response resp) {
    CHECK(resp.which_response_type == rokibo_display_Response_error_tag);
    return resp.response_type.error.code;
}

#define ERROR(name) rokibo_display_ErrorCode_ERROR_CODE_##name
#define VALUES(...) ((Settings){__VA_ARGS__})
#define GIVE(name, value) .has_##name = true, .name = value

static const Request discard = {.which_request_type = rokibo_display_Request_discard_tag};

/* Sets a value the way another Studio client does, without saving it. */
static void set_unsaved(const char *key, int32_t value) {
    CHECK(zmk_custom_setting_set_int32(zmk_custom_setting_find(SUBSYSTEM, key), value,
                                       ZMK_CUSTOM_SETTING_WRITE_MODE_MEMORY) == 0);
}

static void test_apply(void) {
    /* Stored values win over the defaults. The layout of older firmware was taken over. */
    zmk_studio_core_unlock();
    state_of(call(discard));
    const rokibo_display_SettingsState start = get();
    CHECK(!start.unsaved && start.values.logo_ms == 2000 && start.values.layout_us);
    CHECK(start.defaults.logo_ms == 3000 && !start.defaults.layout_us);
    CHECK(start.values.auto_off_seconds == 15);
    CHECK(start.values.battery_low == 20 && start.values.battery_good == 50);
    CHECK(strcmp(stored[1].name, LEGACY_LAYOUT) == 0 && stored[1].len == 0);

    /* Reading works while Studio is locked, changing does not. */
    zmk_studio_core_lock();
    CHECK(get().revision == start.revision);
    CHECK(error_of(call(apply_request(VALUES(GIVE(logo_ms, 0))))) == ERROR(LOCKED));
    CHECK(error_of(call(discard)) == ERROR(LOCKED));
    zmk_studio_core_unlock();
    CHECK(error_of(call((Request){0})) == ERROR(UNSUPPORTED));

    /* One bad value, and nothing changes. */
    saves = 0;
    static const Settings bad[] = {
        {GIVE(auto_off_seconds, 86401), GIVE(layout_us, false)},
        {GIVE(logo_ms, 60001), GIVE(layout_us, false)},
        {GIVE(logo_ms, UINT32_MAX), GIVE(layout_us, false)},
        {GIVE(battery_low, 0), GIVE(layout_us, false)},
        {GIVE(battery_good, 101), GIVE(layout_us, false)},
        /* The limits must fit each other, also if only one is given. */
        {GIVE(battery_low, 51), GIVE(layout_us, false)},
        {GIVE(battery_good, 19), GIVE(layout_us, false)},
        {GIVE(battery_low, 60), GIVE(battery_good, 59)},
    };
    for (size_t i = 0; i < ARRAY_SIZE(bad); i++) {
        CHECK(error_of(call(apply_request(bad[i]))) == ERROR(INVALID_ARGUMENT));
    }
    CHECK(saves == 0 && get().revision == start.revision);

    /* Equal values cause no write. */
    CHECK(state_of(call(apply_request(VALUES(GIVE(logo_ms, 2000))))).revision == start.revision);
    CHECK(saves == 0);

    Request request =
        apply_request(VALUES(GIVE(auto_off_seconds, 0), GIVE(logo_ms, 500), GIVE(battery_low, 60),
                             GIVE(battery_good, 60), GIVE(layout_us, false)));
    request.request_type.apply.has_expected_revision = true;
    request.request_type.apply.expected_revision = start.revision;
    const rokibo_display_SettingsState changed = state_of(call(request));
    CHECK(saves == 5 && !changed.unsaved && changed.revision != start.revision);
    CHECK(changed.revision == get().revision);
    CHECK(dongle_display_auto_off_ms() == 0 && dongle_display_logo_ms() == 500);
    CHECK(dongle_display_battery_low() == 60 && dongle_display_battery_good() == 60);
    CHECK(!dongle_display_layout_us());

    /* The revision is old now. */
    CHECK(error_of(call(request)) == ERROR(CONFLICT));

    /* Another client's unsaved change is neither stored nor lost. */
    set_unsaved("logo_ms", 700);
    CHECK(get().unsaved);
    saves = 0;
    CHECK(error_of(call(apply_request(VALUES(GIVE(auto_off_seconds, 9))))) ==
          ERROR(UNSAVED_CHANGES));
    CHECK(saves == 0 && dongle_display_logo_ms() == 700);
    CHECK(!state_of(call(discard)).unsaved && dongle_display_logo_ms() == 500);

    /* Limits that a client of Custom Settings stored in the wrong order only matter if given. */
    set_unsaved("battery_good", 30);
    CHECK(zmk_custom_setting_save(zmk_custom_setting_find(SUBSYSTEM, "battery_good")) == 0);
    state_of(call(apply_request(VALUES(GIVE(auto_off_seconds, 9)))));
    CHECK(error_of(call(apply_request(VALUES(GIVE(battery_low, 31))))) == ERROR(INVALID_ARGUMENT));
    state_of(call(apply_request(VALUES(GIVE(battery_low, 30)))));
}

/* KEY1 switches the layout at once and saves it later. */
static void test_key1(void) {
    const rokibo_display_SettingsState start = get();
    CHECK(!start.values.layout_us);

    /* A client that read before the switch must not undo it. */
    Request request = apply_request(VALUES(GIVE(logo_ms, 800), GIVE(layout_us, false)));
    request.request_type.apply.has_expected_revision = true;
    request.request_type.apply.expected_revision = start.revision;
    saves = 0;
    dongle_display_toggle_layout();
    CHECK(saves == 0);
    CHECK(error_of(call(request)) == ERROR(CONFLICT));
    CHECK(saves == 1 && get().values.layout_us && dongle_display_layout_us());

    /* Without a revision, both changes are kept. */
    dongle_display_toggle_layout();
    CHECK(state_of(call(apply_request(VALUES(GIVE(logo_ms, 900))))).values.logo_ms == 900);
    CHECK(!get().values.layout_us && !get().unsaved);

    /* If the switch cannot be saved, nothing else changes. */
    saves = 0;
    fail_at = 1;
    fail_count = 2;
    dongle_display_toggle_layout();
    CHECK(error_of(call(apply_request(VALUES(GIVE(logo_ms, 1000))))) == ERROR(STORAGE_FAILED));
    CHECK(saves == 2 && dongle_display_logo_ms() == 900 && dongle_display_layout_us());
    /* The next request tries again. */
    CHECK(state_of(call(apply_request(VALUES(GIVE(logo_ms, 1000))))).values.layout_us);
    CHECK(!get().unsaved);

    /* Discarding gives it up. */
    saves = 0;
    dongle_display_toggle_layout();
    CHECK(state_of(call(discard)).values.layout_us && dongle_display_layout_us());
    fail_at = 0;
    saves = 0;
    state_of(call(apply_request(VALUES(GIVE(logo_ms, 1000)))));
    CHECK(saves == 0);
}

static void test_store_failure(void) {
    const Request change = apply_request(
        VALUES(GIVE(auto_off_seconds, 77), GIVE(logo_ms, 777), GIVE(layout_us, false)));
    const rokibo_display_SettingsState start = get();
    CHECK(start.values.auto_off_seconds == 9 && start.values.logo_ms == 1000);

    /* Whichever write fails, the earlier ones are undone. */
    for (int i = 1; i <= 3; i++) {
        saves = 0;
        fail_at = i;
        fail_count = 1;
        CHECK(error_of(call(change)) == ERROR(STORAGE_FAILED));
        CHECK(saves == i + i - 1);
        CHECK(!get().unsaved && get().revision == start.revision);
        CHECK(dongle_display_auto_off_ms() == 9000 && dongle_display_logo_ms() == 1000);
        CHECK(dongle_display_layout_us());
    }

    /* Undoing fails as well. */
    saves = 0;
    fail_at = 2;
    fail_count = 2;
    CHECK(error_of(call(change)) == ERROR(STATE_UNKNOWN));
    fail_at = 0;
    CHECK(get().values.auto_off_seconds == 77 && !get().unsaved);
}

static void test(struct k_work *work) {
    test_apply();
    test_key1();
    test_store_failure();

    printk("display test: ok\n");
    posix_exit(0);
}

static K_WORK_DELAYABLE_DEFINE(test_work, test);

/* The system work queue may interrupt the other listeners, so wait until they have run. */
static int start(const zmk_event_t *event) {
    k_work_schedule(&test_work, K_MSEC(100));
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(rokibo_display_test, start);
ZMK_SUBSCRIPTION(rokibo_display_test, zmk_custom_settings_initialized);
