#pragma once

#include <stdbool.h>
#include <stdint.h>

/* The IPS display settings edited by Rokibo Studio. Their Kconfig values are the defaults. */
int32_t dongle_display_auto_off_ms(void);
int32_t dongle_display_logo_ms(void);
int dongle_display_battery_low(void);
int dongle_display_battery_good(void);
bool dongle_display_layout_us(void);
void dongle_display_toggle_layout(void);
