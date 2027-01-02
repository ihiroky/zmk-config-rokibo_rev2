/*
 * Runs in a native_sim firmware. Resets the settings like ZMK Studio on a dongle whose halves are
 * simulated, and checks that nothing is erased unless the right half answers.
 */

#include <errno.h>
#include <string.h>

#include <posix_board_if.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/printk.h>

#include <zmk/event_manager.h>
#include <zmk/split/central.h>
#include <zmk/studio/rpc.h>

#include "display_sensor_settings.h"

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printk("reset test:%d: failed: %s\n", __LINE__, #cond);                                \
            posix_exit(1);                                                                         \
        }                                                                                          \
    } while (0)

#define RIGHT 1

static bool right_connected;
/* What sending returns. It fails if the left half, which has no sensor, cannot be reached. */
static int send_result;
/* The requests that get no answer, and the delay of the others. */
static int lost;
static k_timeout_t delay;
static int requests;
static uint32_t last_id;

static void answer(uint32_t id) {
    uint8_t data[12];
    sys_put_le32(id, data);
    sys_put_le32(600, data + 4);
    sys_put_le32(8, data + 8);
    raise_zmk_relay_event_received((struct zmk_relay_event_received){
        .source = RIGHT, .event_name = "rrs", .event_data = data, .event_data_size = sizeof(data)});
}

/* On the system work queue, like the events of ZMK's split transport. */
static void answer_work_handler(struct k_work *work) { answer(last_id); }
static K_WORK_DELAYABLE_DEFINE(answer_work, answer_work_handler);

/* The linker calls this instead of ZMK's function, which has no room for halves without BLE. */
int __wrap_zmk_split_central_send_relay_event(struct zmk_split_relay_event_payload *payload) {
    CHECK(!strcmp(payload->event_type, "rqs") && payload->header.event_data_size == 4);
    requests++;
    last_id = sys_get_le32(payload->event_data);
    if (lost) {
        lost--;
    } else if (right_connected) {
        k_work_reschedule(&answer_work, delay);
    }
    return send_result;
}

/* Takes the place of the first function that erases settings. */
static int erased;

static int erase(void) {
    erased++;
    return 0;
}

ZMK_RPC_SUBSYSTEM_SETTINGS_RESET(custom_settings, erase);

/* Like the handler of ZMK's core subsystem. */
static bool reset(void) {
    erased = 0;
    requests = 0;
    ZMK_RPC_SUBSYSTEM_SETTINGS_RESET_FOREACH(sub) {
        if (sub->callback() < 0) {
            return false;
        }
    }
    return true;
}

static void test_thread(void *a, void *b, void *c) {
    struct display_sensor_settings settings;

    CHECK(!reset() && !erased && requests == 2);

    right_connected = true;
    CHECK(reset() && erased == 1 && requests == 1);
    send_result = -ENOTCONN;
    CHECK(reset() && erased == 1 && requests == 1);
    send_result = 0;

    /* One lost request is repeated, two are not. */
    lost = 1;
    CHECK(reset() && erased == 1 && requests == 2);
    lost = 2;
    CHECK(!reset() && !erased && requests == 2);

    /* A late answer does not count for the next reset. */
    uint32_t late_id = last_id;
    right_connected = false;
    answer(late_id);
    CHECK(!reset() && !erased);

    /* The display still gets its answers, and none of the others. */
    right_connected = true;
    CHECK(!display_sensor_settings_receive(late_id, &settings));
    delay = K_MSEC(100);
    CHECK(display_sensor_settings_request(7) == 0);
    k_sleep(K_MSEC(200));
    CHECK(reset() && erased == 1);
    CHECK(display_sensor_settings_receive(7, &settings));
    CHECK(settings.source == RIGHT && settings.cpi == 600 && settings.report_ms == 8);

    printk("reset test: ok\n");
    posix_exit(0);
}

K_THREAD_DEFINE(reset_test, 4096, test_thread, NULL, NULL, NULL, 5, 0, 100);
