/*
 * SPDX-License-Identifier: MIT
 */

#include <zephyr/settings/settings.h>
#include <zmk/studio/rpc.h>

static int skip(const char *key, size_t len, settings_read_cb read_cb, void *cb_arg, void *param) {
    return 0;
}

/* The NVS backend numbers the stored settings and uses the numbers of erased ones again only after
 * a load, which lowers the highest number in use and counts the settings for the name cache. Without
 * this, saving and resetting in turn gets slower until the next restart. Nothing is applied.
 *
 * ZMK Studio's settings reset calls the registered functions in the order of their names. This one
 * has to come last, after everything is erased. */
static int reset_release_ids(void) {
    /* The settings are already erased, so the reset succeeded even if this does not. */
    (void)settings_load_subtree_direct(NULL, skip, NULL);
    return 0;
}

ZMK_RPC_SUBSYSTEM_SETTINGS_RESET(z_release_ids, reset_release_ids);
