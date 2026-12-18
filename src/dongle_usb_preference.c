#include <zephyr/settings/settings.h>
#include <zmk/endpoints.h>

static int prefer_usb_after_settings_load(void) {
    return zmk_endpoint_set_preferred_transport(ZMK_TRANSPORT_USB);
}

/* Apply the dongle preference after ZMK restores any saved output selection. */
SETTINGS_STATIC_HANDLER_DEFINE_WITH_CPRIO(rokibo_dongle_usb, "rokibo_dongle_usb", NULL, NULL,
                                          prefer_usb_after_settings_load, NULL, 1);
