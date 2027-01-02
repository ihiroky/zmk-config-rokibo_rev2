/*
 * SPDX-License-Identifier: MIT
 */

#include <errno.h>

#include <zephyr/logging/log.h>
#include <zmk/studio/rpc.h>

#include "display_sensor_settings.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

/* The right half stores the sensor settings, and custom_settings reports success even if it cannot
 * reach that half. ZMK Studio's settings reset calls the registered functions in the order of their
 * names and stops at the first failure. This one has to come first, before anything is erased. */
static int reset_right_half_check(void) {
    if (!right_half_answers()) {
        LOG_WRN("The right half does not answer. Nothing was reset.");
        return -ENOTCONN;
    }
    return 0;
}

ZMK_RPC_SUBSYSTEM_SETTINGS_RESET(a_right_half_check, reset_right_half_check);
