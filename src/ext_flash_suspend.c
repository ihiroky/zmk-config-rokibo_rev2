/*
 * SPDX-License-Identifier: MIT
 */

#include <zephyr/device.h>
#include <zephyr/init.h>
#include <zephyr/pm/device.h>

/* The XIAO's external flash is unused, but stays in standby (18 uA typical)
 * until deep sleep. Suspend it at startup to enter deep power-down (0.6 uA).
 * Disabling the QSPI node instead would leave the flash's chip select floating
 * and never send the power-down command. */
static int ext_flash_suspend(void) {
    const struct device *flash = DEVICE_DT_GET(DT_NODELABEL(p25q16h));

    if (!device_is_ready(flash)) {
        return 0;
    }
    return pm_device_action_run(flash, PM_DEVICE_ACTION_SUSPEND);
}

SYS_INIT(ext_flash_suspend, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);
