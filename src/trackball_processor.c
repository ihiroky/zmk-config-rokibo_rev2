#define DT_DRV_COMPAT rokibo_input_processor_trackball

#include <stdlib.h>

#include <drivers/input_processor.h>
#include <zephyr/dt-bindings/input/input-event-codes.h>
#include <zephyr/kernel.h>
#include <zmk/behavior_queue.h>
#include <zmk/hid.h>
#include <zmk/keymap.h>

enum motion_mode { MOVE, SCROLL, ACTION };

struct trackball_action {
    uint32_t layers;
    const uint32_t *modifiers;
    size_t modifier_count;
    struct zmk_behavior_binding bindings[4];
    int32_t tick;
    uint32_t tap_ms;
    uint32_t wait_ms;
};

struct trackball_config {
    uint32_t scroll_layers;
    int32_t scroll_tick;
    bool invert_scroll_x;
    const struct trackball_action *actions;
    size_t action_count;
};

struct trackball_data {
    enum motion_mode mode;
    const struct trackball_action *action;
    int32_t x;
    int32_t y;
    bool awaiting_sync;
};

static bool modifiers_pressed(const struct trackball_action *action) {
    for (size_t i = 0; i < action->modifier_count; i++) {
        if (!zmk_hid_is_pressed(action->modifiers[i])) {
            return false;
        }
    }
    return true;
}

static void select_motion_mode(const struct trackball_config *config, struct trackball_data *data) {
    uint32_t layer = BIT(zmk_keymap_highest_layer_active());
    enum motion_mode mode = MOVE;
    const struct trackball_action *action = NULL;

    if (config->scroll_layers & layer) {
        mode = SCROLL;
    } else {
        for (size_t i = 0; i < config->action_count; i++) {
            if ((config->actions[i].layers & layer) && modifiers_pressed(&config->actions[i])) {
                mode = ACTION;
                action = &config->actions[i];
                break;
            }
        }
    }

    if (data->mode != mode || data->action != action) {
        data->x = 0;
        data->y = 0;
    }
    data->mode = mode;
    data->action = action;
}

static void queue_action(const struct trackball_action *action, unsigned int index) {
    const struct zmk_behavior_binding_event event = {
        .position = INT32_MAX,
        .timestamp = k_uptime_get(),
        .source = ZMK_POSITION_STATE_CHANGE_SOURCE_LOCAL,
    };
    const struct zmk_behavior_binding binding = action->bindings[index];

    if (zmk_behavior_queue_add(&event, binding, true, action->tap_ms) == 0) {
        zmk_behavior_queue_add(&event, binding, false, action->wait_ms);
    }
}

static int handle_motion(const struct device *dev, struct input_event *event, uint32_t param1,
                         uint32_t param2, struct zmk_input_processor_state *state) {
    const struct trackball_config *config = dev->config;
    struct trackball_data *data = dev->data;

    if (event->type != INPUT_EV_REL || (event->code != INPUT_REL_X && event->code != INPUT_REL_Y)) {
        return ZMK_INPUT_PROC_CONTINUE;
    }

    // X and Y arrive separately. Use one mode until the end of each motion report.
    if (!data->awaiting_sync || event->code == INPUT_REL_X) {
        select_motion_mode(config, data);
    }
    data->awaiting_sync = !event->sync;

    if (data->mode == MOVE) {
        return ZMK_INPUT_PROC_CONTINUE;
    }

    if (event->code == INPUT_REL_X) {
        data->x += event->value;
    } else {
        data->y += event->value;
    }
    if (!event->sync) {
        return ZMK_INPUT_PROC_STOP;
    }

    if (data->mode == SCROLL) {
        if (abs(data->y) > config->scroll_tick) {
            event->code = INPUT_REL_WHEEL;
            event->value = data->y > 0 ? -1 : 1;
        } else if (abs(data->x) > config->scroll_tick) {
            event->code = INPUT_REL_HWHEEL;
            event->value = (data->x > 0) == config->invert_scroll_x ? 1 : -1;
        } else {
            return ZMK_INPUT_PROC_STOP;
        }
        data->x = 0;
        data->y = 0;
        return ZMK_INPUT_PROC_CONTINUE;
    }

    if (abs(data->x) > data->action->tick) {
        queue_action(data->action, data->x > 0 ? 0 : 1);
    } else if (abs(data->y) > data->action->tick) {
        queue_action(data->action, data->y > 0 ? 3 : 2);
    } else {
        return ZMK_INPUT_PROC_STOP;
    }
    data->x = 0;
    data->y = 0;
    return ZMK_INPUT_PROC_STOP;
}

static const struct zmk_input_processor_driver_api trackball_api = {
    .handle_event = handle_motion,
};

#define LAYER_BIT(node, prop, i) | BIT(DT_PROP_BY_IDX(node, prop, i))
#define LAYER_MASK(node, prop) (0 DT_FOREACH_PROP_ELEM(node, prop, LAYER_BIT))
#define ACTION_BINDINGS_CHECK(node)                                                                \
    BUILD_ASSERT(DT_PROP_LEN(node, bindings) == 4, "Set four directional trackball bindings");
#define ACTION_CONFIG(node)                                                                        \
    {.layers = LAYER_MASK(node, layers),                                                           \
     .modifiers = (const uint32_t[])DT_PROP(node, modifiers),                                      \
     .modifier_count = DT_PROP_LEN(node, modifiers),                                               \
     .bindings = {LISTIFY(4, ZMK_KEYMAP_EXTRACT_BINDING, (, ), node)},                             \
     .tick = DT_PROP(node, tick),                                                                  \
     .tap_ms = DT_PROP(node, tap_ms),                                                              \
     .wait_ms = DT_PROP(node, wait_ms)},
#define TRACKBALL_DEFINE(inst)                                                                     \
    DT_INST_FOREACH_CHILD(inst, ACTION_BINDINGS_CHECK)                                             \
    static const struct trackball_action actions_##inst[] = {                                      \
        DT_INST_FOREACH_CHILD(inst, ACTION_CONFIG)};                                               \
    static const struct trackball_config config_##inst = {                                         \
        .scroll_layers = LAYER_MASK(DT_DRV_INST(inst), scroll_layers),                             \
        .scroll_tick = DT_INST_PROP(inst, scroll_tick),                                            \
        .invert_scroll_x = DT_INST_PROP(inst, invert_scroll_x),                                    \
        .actions = actions_##inst,                                                                 \
        .action_count = ARRAY_SIZE(actions_##inst),                                                \
    };                                                                                             \
    static struct trackball_data data_##inst;                                                      \
    DEVICE_DT_INST_DEFINE(inst, NULL, NULL, &data_##inst, &config_##inst, POST_KERNEL,             \
                          CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &trackball_api);

DT_INST_FOREACH_STATUS_OKAY(TRACKBALL_DEFINE)
