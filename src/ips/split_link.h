#pragma once

#include <stdbool.h>
#include <stdint.h>

/* The state of the split peripherals by BLE slot, from zero to SPLIT_SLOT_COUNT - 1. */
#define SPLIT_SLOT_COUNT CONFIG_ZMK_SPLIT_BLE_CENTRAL_PERIPHERALS

/* A bit mask of the connected slots. */
uint32_t split_link_connected(void);
/* Increases with every connection, so that a change can be noticed. */
uint32_t split_link_connection_count(void);
/* Disconnections since startup. Stops counting at 100. */
unsigned int split_link_drops(int slot);
/* Returns false while the level is unknown, which includes 0%. */
bool split_link_battery(int slot, uint8_t *level);
/* Measures at most once a second. Call it regularly while the signal strength is shown. It waits
 * for the Bluetooth controller, so do not call it from a Bluetooth callback. */
void split_link_measure_rssi(void);
/* The smoothed signal strength in dBm, or zero while it is unknown. */
int split_link_rssi(int slot);
