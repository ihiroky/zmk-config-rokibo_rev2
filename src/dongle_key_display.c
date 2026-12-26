#include <errno.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/printk.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/hid.h>

#include "dongle_key_display.h"

#define KEY_LINGER_MS 700
#define SHIFT_MASK (MOD_LSFT | MOD_RSFT)

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

enum keyboard_layout {
    KEYBOARD_LAYOUT_JIS = 0,
    KEYBOARD_LAYOUT_US = 1,
};

static enum keyboard_layout keyboard_layout =
    IS_ENABLED(CONFIG_ROKIBO_DISPLAY_DEFAULT_LAYOUT_US) ? KEYBOARD_LAYOUT_US : KEYBOARD_LAYOUT_JIS;

static int load_layout(const char *name, size_t len, settings_read_cb read_cb, void *cb_arg) {
    if (strcmp(name, "layout") != 0) {
        return -ENOENT;
    }
    uint8_t stored;
    if (len != sizeof(stored)) {
        return -EINVAL;
    }
    ssize_t bytes = read_cb(cb_arg, &stored, sizeof(stored));
    if (bytes < 0) {
        return bytes;
    }
    if (bytes == sizeof(stored) &&
        (stored == KEYBOARD_LAYOUT_JIS || stored == KEYBOARD_LAYOUT_US)) {
        keyboard_layout = stored;
    }
    return 0;
}

SETTINGS_STATIC_HANDLER_DEFINE(rokibo_key_display, "rokibo_ips", NULL, load_layout, NULL, NULL);

const char *dongle_key_display_layout_name(void) {
    return keyboard_layout == KEYBOARD_LAYOUT_JIS ? "JIS" : "US";
}

void dongle_key_display_toggle_layout(void) {
    keyboard_layout =
        keyboard_layout == KEYBOARD_LAYOUT_JIS ? KEYBOARD_LAYOUT_US : KEYBOARD_LAYOUT_JIS;
    uint8_t stored = keyboard_layout;
    int err = settings_save_one("rokibo_ips/layout", &stored, sizeof(stored));
    if (err) {
        LOG_WRN("Unable to save key display layout: %d", err);
    }
}

struct key_preview {
    uint32_t usage;
    uint8_t modifiers;
    int64_t visible_until;
};

static struct k_spinlock preview_lock;
static struct key_preview preview;

static int preview_keycode(const zmk_event_t *event) {
    const struct zmk_keycode_state_changed *key = as_zmk_keycode_state_changed(event);
    if ((key->usage_page != HID_USAGE_KEY && key->usage_page != HID_USAGE_CONSUMER) ||
        is_mod(key->usage_page, key->keycode)) {
        return ZMK_EV_EVENT_BUBBLE;
    }

    uint32_t usage = ZMK_HID_USAGE(key->usage_page, key->keycode);
    int64_t until = k_uptime_get() + KEY_LINGER_MS;
    k_spinlock_key_t lock = k_spin_lock(&preview_lock);
    if (key->state && zmk_hid_is_pressed(usage)) {
        /* The IPS module is linked after ZMK's HID listener. Read its effective modifiers. */
        preview = (struct key_preview){
            .usage = usage,
            .modifiers = zmk_hid_get_keyboard_report()->body.modifiers,
            .visible_until = until,
        };
    } else if (!key->state && preview.usage == usage) {
        preview.visible_until = until;
    }
    k_spin_unlock(&preview_lock, lock);
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(rokibo_key_preview, preview_keycode);
ZMK_SUBSCRIPTION(rokibo_key_preview, zmk_keycode_state_changed);

static const char *const keyboard_names[] = {
    [HID_USAGE_KEY_KEYBOARD_RETURN_ENTER] = "Enter",
    [HID_USAGE_KEY_KEYBOARD_ESCAPE] = "Esc",
    [HID_USAGE_KEY_KEYBOARD_DELETE_BACKSPACE] = "Bksp",
    [HID_USAGE_KEY_KEYBOARD_TAB] = "Tab",
    [HID_USAGE_KEY_KEYBOARD_SPACEBAR] = "Space",
    [HID_USAGE_KEY_KEYBOARD_CAPS_LOCK] = "Caps",
    [HID_USAGE_KEY_KEYBOARD_PRINTSCREEN] = "PrtSc",
    [HID_USAGE_KEY_KEYBOARD_SCROLL_LOCK] = "ScrLk",
    [HID_USAGE_KEY_KEYBOARD_PAUSE] = "Pause",
    [HID_USAGE_KEY_KEYBOARD_INSERT] = "Insert",
    [HID_USAGE_KEY_KEYBOARD_HOME] = "Home",
    [HID_USAGE_KEY_KEYBOARD_PAGEUP] = "PgUp",
    [HID_USAGE_KEY_KEYBOARD_DELETE_FORWARD] = "Delete",
    [HID_USAGE_KEY_KEYBOARD_END] = "End",
    [HID_USAGE_KEY_KEYBOARD_PAGEDOWN] = "PgDn",
    [HID_USAGE_KEY_KEYBOARD_RIGHTARROW] = "Right",
    [HID_USAGE_KEY_KEYBOARD_LEFTARROW] = "Left",
    [HID_USAGE_KEY_KEYBOARD_DOWNARROW] = "Down",
    [HID_USAGE_KEY_KEYBOARD_UPARROW] = "Up",
    [HID_USAGE_KEY_KEYPAD_ENTER] = "Num Ent",
    [HID_USAGE_KEY_KEYBOARD_INTERNATIONAL4] = "Henkan",
    [HID_USAGE_KEY_KEYBOARD_INTERNATIONAL5] = "Muhen",
    [HID_USAGE_KEY_KEYBOARD_LANG1] = "Kana",
    [HID_USAGE_KEY_KEYBOARD_LANG2] = "Eisu",
};

static void keyboard_text(uint16_t code, bool shifted, enum keyboard_layout layout, char *text,
                          size_t size) {
    const bool jis = layout == KEYBOARD_LAYOUT_JIS;
    const char *digits = shifted ? (jis ? "!\"#$%&'()0" : "!@#$%^&*()") : "1234567890";
    /* JIS symbol positions used by config/keys_jp.h. */
    static const char jis_symbols[][2] = {
        [HID_USAGE_KEY_KEYBOARD_MINUS_AND_UNDERSCORE] = {'-', '='},
        [HID_USAGE_KEY_KEYBOARD_EQUAL_AND_PLUS] = {'^', '~'},
        [HID_USAGE_KEY_KEYBOARD_LEFT_BRACKET_AND_LEFT_BRACE] = {'@', '`'},
        [HID_USAGE_KEY_KEYBOARD_RIGHT_BRACKET_AND_RIGHT_BRACE] = {'[', '{'},
        [HID_USAGE_KEY_KEYBOARD_BACKSLASH_AND_PIPE] = {']', '}'},
        [HID_USAGE_KEY_KEYBOARD_SEMICOLON_AND_COLON] = {';', '+'},
        [HID_USAGE_KEY_KEYBOARD_APOSTROPHE_AND_QUOTE] = {':', '*'},
        [HID_USAGE_KEY_KEYBOARD_COMMA_AND_LESS_THAN] = {',', '<'},
        [HID_USAGE_KEY_KEYBOARD_PERIOD_AND_GREATER_THAN] = {'.', '>'},
        [HID_USAGE_KEY_KEYBOARD_SLASH_AND_QUESTION_MARK] = {'/', '?'},
        [HID_USAGE_KEY_KEYBOARD_INTERNATIONAL1] = {'\\', '_'},
        [HID_USAGE_KEY_KEYBOARD_INTERNATIONAL3] = {0, '|'},
    };
    static const char us_symbols[][2] = {
        [HID_USAGE_KEY_KEYBOARD_MINUS_AND_UNDERSCORE] = {'-', '_'},
        [HID_USAGE_KEY_KEYBOARD_EQUAL_AND_PLUS] = {'=', '+'},
        [HID_USAGE_KEY_KEYBOARD_LEFT_BRACKET_AND_LEFT_BRACE] = {'[', '{'},
        [HID_USAGE_KEY_KEYBOARD_RIGHT_BRACKET_AND_RIGHT_BRACE] = {']', '}'},
        [HID_USAGE_KEY_KEYBOARD_BACKSLASH_AND_PIPE] = {'\\', '|'},
        [HID_USAGE_KEY_KEYBOARD_SEMICOLON_AND_COLON] = {';', ':'},
        [HID_USAGE_KEY_KEYBOARD_APOSTROPHE_AND_QUOTE] = {'\'', '"'},
        [HID_USAGE_KEY_KEYBOARD_GRAVE_ACCENT_AND_TILDE] = {'\x60', '~'},
        [HID_USAGE_KEY_KEYBOARD_COMMA_AND_LESS_THAN] = {',', '<'},
        [HID_USAGE_KEY_KEYBOARD_PERIOD_AND_GREATER_THAN] = {'.', '>'},
        [HID_USAGE_KEY_KEYBOARD_SLASH_AND_QUESTION_MARK] = {'/', '?'},
    };
    const char (*symbols)[2] = jis ? jis_symbols : us_symbols;
    size_t symbol_count = jis ? ARRAY_SIZE(jis_symbols) : ARRAY_SIZE(us_symbols);

    if (code >= HID_USAGE_KEY_KEYBOARD_A && code <= HID_USAGE_KEY_KEYBOARD_Z) {
        snprintk(text, size, "%c", (shifted ? 'A' : 'a') + code - HID_USAGE_KEY_KEYBOARD_A);
    } else if (code >= HID_USAGE_KEY_KEYBOARD_1_AND_EXCLAMATION &&
               code <= HID_USAGE_KEY_KEYBOARD_0_AND_RIGHT_PARENTHESIS) {
        snprintk(text, size, "%c", digits[code - HID_USAGE_KEY_KEYBOARD_1_AND_EXCLAMATION]);
    } else if (code >= HID_USAGE_KEY_KEYBOARD_F1 && code <= HID_USAGE_KEY_KEYBOARD_F12) {
        snprintk(text, size, "F%u", (unsigned int)(code - HID_USAGE_KEY_KEYBOARD_F1 + 1));
    } else if (code >= HID_USAGE_KEY_KEYBOARD_F13 && code <= HID_USAGE_KEY_KEYBOARD_F24) {
        snprintk(text, size, "F%u", (unsigned int)(code - HID_USAGE_KEY_KEYBOARD_F13 + 13));
    } else if (code < symbol_count && symbols[code][shifted]) {
        snprintk(text, size, "%c", symbols[code][shifted]);
    } else if (jis && code == HID_USAGE_KEY_KEYBOARD_GRAVE_ACCENT_AND_TILDE) {
        snprintk(text, size, "Zen/Han");
    } else if (jis && code == HID_USAGE_KEY_KEYBOARD_INTERNATIONAL3) {
        snprintk(text, size, "Yen");
    } else if (code < ARRAY_SIZE(keyboard_names) && keyboard_names[code]) {
        snprintk(text, size, "%s", keyboard_names[code]);
    } else {
        snprintk(text, size, "K %02X", (unsigned int)code);
    }
}

static void consumer_text(uint16_t code, char *text, size_t size) {
    static const struct {
        uint16_t usage;
        const char *name;
    } names[] = {
        {HID_USAGE_CONSUMER_MUTE, "Mute"},
        {HID_USAGE_CONSUMER_VOLUME_INCREMENT, "Vol+"},
        {HID_USAGE_CONSUMER_VOLUME_DECREMENT, "Vol-"},
        {HID_USAGE_CONSUMER_DISPLAY_BRIGHTNESS_INCREMENT, "Bright+"},
        {HID_USAGE_CONSUMER_DISPLAY_BRIGHTNESS_DECREMENT, "Bright-"},
        {HID_USAGE_CONSUMER_PLAY_PAUSE, "Play/P"},
        {HID_USAGE_CONSUMER_SCAN_NEXT_TRACK, "Next"},
        {HID_USAGE_CONSUMER_SCAN_PREVIOUS_TRACK, "Prev"},
    };

    for (size_t i = 0; i < ARRAY_SIZE(names); i++) {
        if (names[i].usage == code) {
            snprintk(text, size, "%s", names[i].name);
            return;
        }
    }
    snprintk(text, size, "C %03X", (unsigned int)code);
}

static void modifier_text(uint8_t mods, char *text, size_t size) {
    const bool ctrl = mods & (MOD_LCTL | MOD_RCTL);
    const bool shift = mods & SHIFT_MASK;
    const bool alt = mods & (MOD_LALT | MOD_RALT);
    const bool gui = mods & (MOD_LGUI | MOD_RGUI);
    unsigned int groups = ctrl + shift + alt + gui;

    if (groups >= 3) {
        snprintk(text, size, "%s%s%s%s", ctrl ? "C " : "", shift ? "S " : "", alt ? "A " : "",
                 gui ? "G" : "");
    } else {
        snprintk(text, size, "%s%s%s%s", ctrl ? "Ctrl " : "", shift ? "Shift " : "",
                 alt ? "Alt " : "", gui ? "GUI" : "");
    }
    size_t len = strlen(text);
    if (len && text[len - 1] == ' ') {
        text[len - 1] = '\0';
    }
}

void dongle_key_display_text(char *modifiers, size_t modifiers_size, char *key, size_t key_size) {
    k_spinlock_key_t lock = k_spin_lock(&preview_lock);
    struct key_preview shown = preview;
    k_spin_unlock(&preview_lock, lock);

    uint8_t live_modifiers = zmk_hid_get_keyboard_report()->body.modifiers;
    modifier_text(live_modifiers, modifiers, modifiers_size);

    bool held = shown.usage && zmk_hid_is_pressed(shown.usage);
    if (!shown.usage || (!held && k_uptime_get() >= shown.visible_until)) {
        key[0] = '\0';
        return;
    }
    if (ZMK_HID_USAGE_PAGE(shown.usage) == HID_USAGE_KEY) {
        uint8_t mods = held ? live_modifiers : shown.modifiers;
        keyboard_text(ZMK_HID_USAGE_ID(shown.usage), mods & SHIFT_MASK, keyboard_layout, key,
                      key_size);
    } else {
        consumer_text(ZMK_HID_USAGE_ID(shown.usage), key, key_size);
    }
}
