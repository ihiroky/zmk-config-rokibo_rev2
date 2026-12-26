#include <zephyr/device.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>

#include "motion.h"

#define MOTION_LINGER_MS 700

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

int dongle_motion[2];
static int64_t motion_end;

void dongle_motion_tick(int64_t now) {
    int x = atomic_set(&motion_counts[0], 0);
    int y = atomic_set(&motion_counts[1], 0);
    if (x || y) {
        dongle_motion[0] = CLAMP(x, -MOTION_LIMIT, MOTION_LIMIT);
        dongle_motion[1] = CLAMP(y, -MOTION_LIMIT, MOTION_LIMIT);
        motion_end = now + MOTION_LINGER_MS;
    } else if (now >= motion_end) {
        dongle_motion[0] = dongle_motion[1] = 0;
    }
}
