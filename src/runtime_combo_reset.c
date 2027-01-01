/*
 * SPDX-License-Identifier: MIT
 */

#include <cormoran/runtime_combo/runtime_combo.h>
#include <zmk/studio/rpc.h>

/* ZMK Studio's settings reset calls the registered functions in the order of
 * their names. This one has to come after custom_settings, which erases the
 * stored combos. The key matching works on a decoded copy of them that only
 * this call rebuilds. */
static int runtime_combo_reset(void) {
  zmk_runtime_combo_invalidate_cache();
  return 0;
}

ZMK_RPC_SUBSYSTEM_SETTINGS_RESET(runtime_combo, runtime_combo_reset);
