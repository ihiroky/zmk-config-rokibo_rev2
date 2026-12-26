#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/byteorder.h>

#include <zmk/split/central.h>
#include <zmk/split/transport/central.h>

#include "split_link.h"

#define RSSI_REFRESH_MS 1000

/* Exported by the ZMK split BLE central in the pinned revision. */
int peripheral_slot_index_for_conn(struct bt_conn *conn);

/* Zero denotes an untracked connection. The display queue reads the atomic counters. */
static uint8_t slot_by_conn[CONFIG_BT_MAX_CONN];
static atomic_t split_drops[SPLIT_SLOT_COUNT];
static atomic_t connection_count;

static void split_connected(struct bt_conn *conn, uint8_t err) {
    /* Zephyr calls static listeners after ZMK's registered split callbacks. */
    int slot = err ? -1 : peripheral_slot_index_for_conn(conn);
    slot_by_conn[bt_conn_index(conn)] = slot >= 0 && slot < SPLIT_SLOT_COUNT ? slot + 1 : 0;
    if (slot >= 0) {
        atomic_inc(&connection_count);
    }
}

static void split_disconnected(struct bt_conn *conn, uint8_t reason) {
    ARG_UNUSED(reason);
    uint8_t index = bt_conn_index(conn);
    uint8_t slot = slot_by_conn[index];
    slot_by_conn[index] = 0;

    /* ZMK has already released its slot. Use the mapping captured at connection. */
    if (slot && atomic_get(&split_drops[slot - 1]) < 100) {
        atomic_inc(&split_drops[slot - 1]);
    }
}

BT_CONN_CB_DEFINE(split_link_cb) = {
    .connected = split_connected,
    .disconnected = split_disconnected,
};

/* Smoothed signal strength for each slot. Zero means there is no measurement. */
static int split_rssi[SPLIT_SLOT_COUNT];

static bool read_rssi(struct bt_conn *conn, int8_t *rssi) {
    uint16_t handle;
    if (bt_hci_get_conn_handle(conn, &handle)) {
        return false;
    }
    struct net_buf *command =
        bt_hci_cmd_create(BT_HCI_OP_READ_RSSI, sizeof(struct bt_hci_cp_read_rssi));
    if (!command) {
        return false;
    }
    struct bt_hci_cp_read_rssi *params = net_buf_add(command, sizeof(*params));
    params->handle = sys_cpu_to_le16(handle);

    struct net_buf *response;
    if (bt_hci_cmd_send_sync(BT_HCI_OP_READ_RSSI, command, &response)) {
        return false;
    }
    *rssi = ((struct bt_hci_rp_read_rssi *)response->data)->rssi;
    net_buf_unref(response);
    /* 127 is "not available". The controller starts at the same value with its sign inverted. */
    return *rssi < 0 && *rssi > -127;
}

static void measure_connection(struct bt_conn *conn, void *user_data) {
    uint32_t *measured = user_data;
    uint8_t slot = slot_by_conn[bt_conn_index(conn)];
    int8_t rssi;
    if (!slot || !read_rssi(conn, &rssi)) {
        return;
    }
    int *average = &split_rssi[slot - 1];
    *average = *average ? DIV_ROUND_CLOSEST(*average * 3 + rssi, 4) : rssi;
    *measured |= BIT(slot - 1);
}

void split_link_measure_rssi(void) {
    static int64_t next_read;
    int64_t now = k_uptime_get();
    if (now < next_read) {
        return;
    }
    next_read = now + RSSI_REFRESH_MS;

    uint32_t measured = 0;
    bt_conn_foreach(BT_CONN_TYPE_LE, measure_connection, &measured);
    for (int slot = 0; slot < SPLIT_SLOT_COUNT; slot++) {
        if (!(measured & BIT(slot))) {
            split_rssi[slot] = 0;
        }
    }
}

uint32_t split_link_connected(void) {
    uint8_t sources[SPLIT_SLOT_COUNT];
    uint32_t connected = 0;
    STRUCT_SECTION_FOREACH(zmk_split_transport_central, transport) {
        if (transport->api->get_available_source_ids && transport->api->get_status &&
            transport->api->get_status().enabled) {
            int count = transport->api->get_available_source_ids(sources);
            for (int i = 0; i < count; i++) {
                connected |= BIT(sources[i]);
            }
        }
    }
    return connected;
}

uint32_t split_link_connection_count(void) { return atomic_get(&connection_count); }

unsigned int split_link_drops(int slot) { return atomic_get(&split_drops[slot]); }

bool split_link_battery(int slot, uint8_t *level) {
    /* ZMK initializes the cache to zero and clears it to zero on disconnect. */
    return !zmk_split_central_get_peripheral_battery_level(slot, level) && *level > 0 &&
           *level <= 100;
}

int split_link_rssi(int slot) { return split_rssi[slot]; }
