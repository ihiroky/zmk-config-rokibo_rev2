/*
 * Runs in a native_sim firmware with settings in a simulated flash. Saves and resets settings in
 * turn without a restart, and checks that the numbers of the erased settings are used again.
 */

#include <stdio.h>

#include <posix_board_if.h>
#include <zephyr/fs/nvs.h>
#include <zephyr/kernel.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/printk.h>

#include <zmk/studio/rpc.h>

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printk("reset-ids test:%d: failed: %s\n", __LINE__, #cond);                            \
            posix_exit(1);                                                                         \
        }                                                                                          \
    } while (0)

/* Where Zephyr's NVS backend stores the highest number in use. */
#define LAST_ID 0x8000

#define KEYS 40

static int applied;

static int apply(const char *name, size_t len, settings_read_cb read_cb, void *cb_arg) {
    applied++;
    return 0;
}

SETTINGS_STATIC_HANDLER_DEFINE(reset_ids_test, "test", NULL, apply, NULL, NULL);

static void key_name(char *name, size_t size, int key) { snprintf(name, size, "test/key/%d", key); }

/* Runs after the keymap's function, which loads the settings as well. */
static int erase(void) {
    char name[20];
    for (int i = 0; i < KEYS; i++) {
        key_name(name, sizeof(name), i);
        CHECK(settings_delete(name) == 0);
    }
    return 0;
}

ZMK_RPC_SUBSYSTEM_SETTINGS_RESET(test_erase, erase);

/* Like the handler of ZMK's core subsystem. */
static bool reset(void) {
    ZMK_RPC_SUBSYSTEM_SETTINGS_RESET_FOREACH(sub) {
        if (sub->callback() < 0) {
            return false;
        }
    }
    return true;
}

static int last_id(void) {
    void *nvs;
    uint16_t id;
    CHECK(settings_storage_get(&nvs) == 0);
    CHECK(nvs_read(nvs, LAST_ID, &id, sizeof(id)) == sizeof(id));
    return id - LAST_ID;
}

static void save_keys(void) {
    char name[20];
    for (int i = 0; i < KEYS; i++) {
        key_name(name, sizeof(name), i);
        CHECK(settings_save_one(name, &i, sizeof(i)) == 0);
    }
}

static int read_kept(const char *key, size_t len, settings_read_cb read_cb, void *cb_arg,
                     void *param) {
    return read_cb(cb_arg, param, sizeof(uint32_t)) == sizeof(uint32_t) ? 0 : -EIO;
}

static void test_thread(void *a, void *b, void *c) {
    /* A reset leaves some settings, such as the Bluetooth pairings. */
    uint32_t kept = 0x12345678;
    CHECK(settings_save_one("test/kept", &kept, sizeof(kept)) == 0);
    int before = last_id();
    applied = 0;

    for (int i = 0; i < 5; i++) {
        save_keys();
        CHECK(last_id() == before + KEYS);
        CHECK(reset());
        CHECK(last_id() == before);
    }
    CHECK(!applied);

    kept = 0;
    CHECK(settings_load_subtree_direct("test/kept", read_kept, &kept) == 0);
    CHECK(kept == 0x12345678);

    printk("reset-ids test: ok\n");
    posix_exit(0);
}

K_THREAD_DEFINE(reset_ids_test, 4096, test_thread, NULL, NULL, NULL, 5, 0, 100);
