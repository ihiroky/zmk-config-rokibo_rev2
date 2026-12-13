#include <zephyr/device.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/usb/usb_device.h>
#include <zephyr/usb/class/usb_hid.h>

#include <zmk/event_manager.h>
#include <zmk/events/battery_state_changed.h>
#include <zmk/events/usb_conn_state_changed.h>
#include <zmk/usb.h>

LOG_MODULE_REGISTER(rokibo_battery_hid, CONFIG_ZMK_LOG_LEVEL);

#define BATTERY_REPORT_ID 0x01
#define BATTERY_UNKNOWN 0xFF
#define BATTERY_REPORT_INTERVAL K_SECONDS(5)
#define BATTERY_HID_INIT_PRIORITY 91

BUILD_ASSERT(BATTERY_HID_INIT_PRIORITY < CONFIG_ZMK_USB_INIT_PRIORITY);

/* zmk-split-battery-tray matches usage page 0xFF00 and reads two BLE slot values. */
static const uint8_t battery_report_descriptor[] = {
    0x06, 0x00, 0xFF,        /* Vendor usage page 0xFF00 */
    0x09, 0x01,              /* Usage 1 */
    0xA1, 0x01,              /* Application collection */
    0x85, BATTERY_REPORT_ID,
    0x15, 0x00,              /* Logical minimum 0 */
    0x26, 0xFF, 0x00,        /* Logical maximum 255 */
    0x75, 0x08,              /* 8 bits per value */
    0x95, 0x02,              /* Two values */
    0x19, 0x01, 0x29, 0x02,  /* Usages 1 and 2 */
    0x81, 0x02,              /* Input (data, variable, absolute) */
    0xC0,
};

static const struct device *battery_hid;
/* Both ZMK event producers and the report work run on the system workqueue. */
static uint8_t battery_levels[] = {BATTERY_UNKNOWN, BATTERY_UNKNOWN};

/* The USB controller reads this buffer asynchronously. */
static uint8_t battery_report[] = {BATTERY_REPORT_ID, BATTERY_UNKNOWN, BATTERY_UNKNOWN};
static K_SEM_DEFINE(battery_endpoint_ready, 1, 1);

static void battery_report_complete(const struct device *dev) {
    ARG_UNUSED(dev);
    k_sem_give(&battery_endpoint_ready);
}

static const struct hid_ops battery_hid_ops = {
    .int_in_ready = battery_report_complete,
};

static bool battery_usb_ready(void) {
    return battery_hid && zmk_usb_is_hid_ready() && zmk_usb_get_status() != USB_DC_SUSPEND;
}

static void send_battery_report(struct k_work *work) {
    if (!battery_usb_ready()) {
        return;
    }

    if (k_sem_take(&battery_endpoint_ready, K_NO_WAIT) == 0) {
        battery_report[1] = battery_levels[0];
        battery_report[2] = battery_levels[1];
        int err = hid_int_ep_write(battery_hid, battery_report, sizeof(battery_report), NULL);
        if (err) {
            k_sem_give(&battery_endpoint_ready);
            LOG_DBG("Battery HID write failed: %d", err);
        }
    }

    /* A reader opening hidraw later receives the latest value, even if it hasn't changed. */
    k_work_schedule(k_work_delayable_from_work(work), BATTERY_REPORT_INTERVAL);
}

static K_WORK_DELAYABLE_DEFINE(battery_report_work, send_battery_report);

static int battery_hid_listener(const zmk_event_t *event) {
    const struct zmk_peripheral_battery_state_changed *battery =
        as_zmk_peripheral_battery_state_changed(event);

    if (battery) {
        if (battery->source < ARRAY_SIZE(battery_levels) &&
            battery_levels[battery->source] != battery->state_of_charge) {
            battery_levels[battery->source] = battery->state_of_charge;
            if (battery_usb_ready()) {
                k_work_reschedule(&battery_report_work, K_NO_WAIT);
            }
        }
    } else {
        /* Re-enumeration can discard a transfer without a completion callback. */
        if (zmk_usb_get_status() == USB_DC_CONFIGURED) {
            k_sem_give(&battery_endpoint_ready);
        }
        if (battery_usb_ready()) {
            k_work_reschedule(&battery_report_work, K_NO_WAIT);
        } else {
            k_work_cancel_delayable(&battery_report_work);
        }
    }

    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(rokibo_battery_hid, battery_hid_listener);
ZMK_SUBSCRIPTION(rokibo_battery_hid, zmk_peripheral_battery_state_changed);
ZMK_SUBSCRIPTION(rokibo_battery_hid, zmk_usb_conn_state_changed);

static int battery_hid_init(void) {
    const struct device *dev = device_get_binding("HID_1");
    if (!dev) {
        LOG_ERR("Battery HID interface unavailable");
        return -ENODEV;
    }

    usb_hid_register_device(dev, battery_report_descriptor, sizeof(battery_report_descriptor),
                            &battery_hid_ops);
    int err = usb_hid_init(dev);
    if (!err) {
        battery_hid = dev;
    }
    return err;
}

SYS_INIT(battery_hid_init, APPLICATION, BATTERY_HID_INIT_PRIORITY);
