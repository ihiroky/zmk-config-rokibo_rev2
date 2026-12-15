#include <errno.h>

#include <zmk/behavior_queue.h>
#include <zmk/hid.h>
#include <zmk/keymap.h>

BUILD_ASSERT(!IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL),
             "The trackball split shield must run as a peripheral");

#define COUNT_CHILD(node) +1
BUILD_ASSERT((0 DT_FOREACH_CHILD(DT_NODELABEL(trackball), COUNT_CHILD)) == 0,
             "The trackball peripheral must forward motion without local actions");

// The PMW3610 fork calls these APIs even when no layer actions are configured.
// ZMK only links their implementations on the central. This build forwards motion.
zmk_keymap_layer_index_t zmk_keymap_highest_layer_active(void) { return 0; }

bool zmk_hid_is_pressed(uint32_t usage) { return false; }

int zmk_behavior_queue_add(const struct zmk_behavior_binding_event *event,
                           const struct zmk_behavior_binding behavior, bool press, uint32_t wait) {
    return -ENOTSUP;
}
