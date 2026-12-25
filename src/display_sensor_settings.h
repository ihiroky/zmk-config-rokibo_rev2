#pragma once

#include <stdbool.h>
#include <stdint.h>

struct display_sensor_settings {
    uint8_t source;
    uint32_t cpi;
    uint32_t report_ms;
};

int display_sensor_settings_request(uint32_t id);
bool display_sensor_settings_receive(uint32_t id, struct display_sensor_settings *settings);
