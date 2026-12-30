#define DT_DRV_COMPAT rokibo_behavior_central_reset

#include <zephyr/device.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/reboot.h>
#if IS_ENABLED(CONFIG_RETENTION_BOOT_MODE)
#include <zephyr/retention/bootmode.h>
#endif

#include <drivers/behavior.h>
#include <zmk/behavior.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

struct central_reset_config {
#if IS_ENABLED(CONFIG_RETENTION_BOOT_MODE)
    enum BOOT_MODE_TYPES boot_mode;
#else
    int type;
#endif
};

static int on_pressed(struct zmk_behavior_binding *binding,
                      struct zmk_behavior_binding_event event) {
    const struct device *dev = zmk_behavior_get_binding(binding->behavior_dev);
    const struct central_reset_config *config = dev->config;

#if IS_ENABLED(CONFIG_RETENTION_BOOT_MODE)
    int ret = bootmode_set(config->boot_mode);
    if (ret < 0) {
        LOG_ERR("Failed to set the boot mode (%d)", ret);
        return ZMK_BEHAVIOR_OPAQUE;
    }
    sys_reboot(SYS_REBOOT_WARM);
#else
    sys_reboot(config->type);
#endif

    return ZMK_BEHAVIOR_OPAQUE;
}

/* ZMK's own reset behavior is the same except for its locality, EVENT_SOURCE, which restarts the
 * half with the key. */
static const struct behavior_driver_api central_reset_api = {
    .binding_pressed = on_pressed,
    .locality = BEHAVIOR_LOCALITY_CENTRAL,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .get_parameter_metadata = zmk_behavior_get_empty_param_metadata,
#endif
};

#define CENTRAL_RESET_INST(n)                                                                      \
    static const struct central_reset_config central_reset_config_##n = {                          \
        COND_CODE_1(IS_ENABLED(CONFIG_RETENTION_BOOT_MODE),                                        \
                    (.boot_mode = DT_INST_PROP(n, bootloader) ? BOOT_MODE_TYPE_BOOTLOADER          \
                                                              : BOOT_MODE_TYPE_NORMAL),            \
                    (.type = DT_INST_PROP(n, type))),                                              \
    };                                                                                             \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, NULL, &central_reset_config_##n, POST_KERNEL,           \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &central_reset_api);

DT_INST_FOREACH_STATUS_OKAY(CENTRAL_RESET_INST)
