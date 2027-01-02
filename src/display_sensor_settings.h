#pragma once

#include <stdbool.h>
#include <stdint.h>

struct display_sensor_settings {
    uint8_t source;
    uint32_t cpi;
    uint32_t report_ms;
};

/* The ids from BIT(30) to BIT(31) - 1 are reserved for right_half_answers(). */
int display_sensor_settings_request(uint32_t id);
bool display_sensor_settings_receive(uint32_t id, struct display_sensor_settings *settings);

/* Asks the right half, the only one with the sensor, and waits for its answer. This must not run on
 * the system work queue, which receives the answer, and only on one thread at a time. */
bool right_half_answers(void);
