#pragma once

#include <stdbool.h>
#include <stdint.h>

#define BOARD_MIC_STEPS 12

struct board_readings {
    bool motion_valid;
    int16_t acceleration_mg[3];
    int16_t angular_rate_dps[3];
    bool mic_valid;
    uint16_t mic_peak;
    uint8_t mic_level;
};

void board_sensors_read(struct board_readings *readings);
void board_sensors_stop(void);
