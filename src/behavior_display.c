#define DT_DRV_COMPAT rokibo_behavior_display

#include <zephyr/device.h>
#include <drivers/behavior.h>
#include <zmk/behavior.h>

#include <dt-bindings/rokibo/display.h>

#include "dongle_display.h"

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)

#define COMMAND(name, command)                                                                     \
    {                                                                                              \
        .display_name = name, .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = command,       \
    }

static const struct behavior_parameter_value_metadata commands[] = {
    COMMAND("Toggle On/Off", IPS_TOG),     COMMAND("Turn On", IPS_ON),
    COMMAND("Turn Off", IPS_OFF),          COMMAND("Next Page", IPS_NEXT),
    COMMAND("Previous Page", IPS_PREV),    COMMAND("Status Page", IPS_STATUS),
    COMMAND("Trackball Page", IPS_BALL),   COMMAND("Sensor Page", IPS_SENSOR),
    COMMAND("Logo", IPS_LOGO),             COMMAND("Cycle Brightness", IPS_BRI),
};

static const struct behavior_parameter_metadata_set command_set = {
    .param1_values = commands,
    .param1_values_len = ARRAY_SIZE(commands),
};

static const struct behavior_parameter_metadata metadata = {
    .sets = &command_set,
    .sets_len = 1,
};

#endif

static int on_pressed(struct zmk_behavior_binding *binding,
                      struct zmk_behavior_binding_event event) {
    /* The keymap is shared, so centrals without the display accept the key and do nothing. */
    if (IS_ENABLED(CONFIG_SHIELD_ROKIBO_REV2_XIAO_IPS)) {
        dongle_display_command(binding->param1);
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_released(struct zmk_behavior_binding *binding,
                       struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api display_behavior_api = {
    .binding_pressed = on_pressed,
    .binding_released = on_released,
    .locality = BEHAVIOR_LOCALITY_CENTRAL,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .parameter_metadata = &metadata,
#endif
};

BEHAVIOR_DT_INST_DEFINE(0, NULL, NULL, NULL, NULL, POST_KERNEL, CONFIG_KERNEL_INIT_PRIORITY_DEFAULT,
                        &display_behavior_api);
