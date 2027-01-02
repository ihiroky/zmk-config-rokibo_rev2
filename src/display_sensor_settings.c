#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/byteorder.h>
#include <zmk/event_manager.h>

#include "display_sensor_settings.h"

/* A read-only request keyed by id, followed by that id and two uint32 values. */
#define SETTINGS_QUERY "rqs"
#define SETTINGS_REPLY "rrs"
#define QUERY_SIZE 4
#define REPLY_SIZE 12

#if IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)

#include <zmk/split/central.h>

struct settings_reply {
    uint32_t id;
    struct display_sensor_settings settings;
};

K_MSGQ_DEFINE(settings_replies, sizeof(struct settings_reply), 2, 4);

int display_sensor_settings_request(uint32_t id) {
    struct zmk_split_relay_event_payload request = {
        .header = {.event_data_size = QUERY_SIZE, .event_type_size = sizeof(SETTINGS_QUERY) - 1},
        .event_type = SETTINGS_QUERY,
    };
    sys_put_le32(id, request.event_data);
    return zmk_split_central_send_relay_event(&request);
}

bool display_sensor_settings_receive(uint32_t id, struct display_sensor_settings *settings) {
    struct settings_reply reply;
    while (k_msgq_get(&settings_replies, &reply, K_NO_WAIT) == 0) {
        if (reply.id == id) {
            *settings = reply.settings;
            return true;
        }
    }
    return false;
}

#define PRESENCE_ID BIT(30)
#define PRESENCE_ATTEMPTS 2
#define PRESENCE_TIMEOUT K_SECONDS(1)

static atomic_t presence_id = ATOMIC_INIT(PRESENCE_ID);
static K_SEM_DEFINE(presence_answer, 0, 1);

static bool is_presence_id(uint32_t id) { return (id & (BIT(31) | BIT(30))) == PRESENCE_ID; }

bool right_half_answers(void) {
    for (int attempt = 0; attempt < PRESENCE_ATTEMPTS; attempt++) {
        uint32_t id = PRESENCE_ID | ((atomic_get(&presence_id) + 1) & BIT_MASK(30));
        atomic_set(&presence_id, id);
        /* From here on, late answers to earlier requests no longer count. */
        k_sem_reset(&presence_answer);
        /* An error may concern only the left half, so wait for the answer anyway. */
        display_sensor_settings_request(id);
        if (k_sem_take(&presence_answer, PRESENCE_TIMEOUT) == 0) {
            return true;
        }
    }
    return false;
}

static int settings_listener(const zmk_event_t *eh) {
    const struct zmk_relay_event_received *event = as_zmk_relay_event_received(eh);
    if (strcmp(event->event_name, SETTINGS_REPLY) || event->event_data_size != REPLY_SIZE) {
        return ZMK_EV_EVENT_BUBBLE;
    }

    struct settings_reply reply = {
        .id = sys_get_le32(event->event_data),
        .settings = {
            .source = event->source,
            .cpi = sys_get_le32(event->event_data + 4),
            .report_ms = sys_get_le32(event->event_data + 8),
        },
    };
    if (is_presence_id(reply.id)) {
        if (reply.id == (uint32_t)atomic_get(&presence_id)) {
            k_sem_give(&presence_answer);
        }
        return ZMK_EV_EVENT_HANDLED;
    }
    k_msgq_put(&settings_replies, &reply, K_NO_WAIT);
    return ZMK_EV_EVENT_HANDLED;
}

#else

#include <cormoran/pmw3610/pmw3610_api.h>
#include <zmk/split/peripheral.h>

static int settings_listener(const zmk_event_t *eh) {
    const struct zmk_relay_event_received *event = as_zmk_relay_event_received(eh);
    if (strcmp(event->event_name, SETTINGS_QUERY) || event->event_data_size != QUERY_SIZE) {
        return ZMK_EV_EVENT_BUBBLE;
    }

    struct pmw3610_runtime_config config;
    const struct device *sensor = pmw3610_get_device(0);
    if (!sensor || !pmw3610_is_ready(sensor) || pmw3610_get_runtime_config(sensor, &config)) {
        return ZMK_EV_EVENT_HANDLED;
    }

    struct zmk_split_transport_peripheral_event reply = {
        .type = ZMK_SPLIT_TRANSPORT_PERIPHERAL_EVENT_TYPE_RELAY_EVENT,
        .data.relay_event = {
            .header = {.event_data_size = REPLY_SIZE, .event_type_size = sizeof(SETTINGS_REPLY) - 1},
            .event_type = SETTINGS_REPLY,
        },
    };
    uint8_t *data = reply.data.relay_event.event_data;
    memcpy(data, event->event_data, QUERY_SIZE);
    sys_put_le32(config.cpi, data + 4);
    sys_put_le32(config.report_interval_min_ms, data + 8);
    zmk_split_peripheral_report_event(&reply);
    return ZMK_EV_EVENT_HANDLED;
}

#endif

ZMK_LISTENER(rokibo_display_sensor_settings, settings_listener);
ZMK_SUBSCRIPTION(rokibo_display_sensor_settings, zmk_relay_event_received);
