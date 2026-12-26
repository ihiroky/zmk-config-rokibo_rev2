#pragma once

#include <stddef.h>

const char *dongle_key_display_layout_name(void);
void dongle_key_display_toggle_layout(void);
void dongle_key_display_text(char *modifiers, size_t modifiers_size, char *key, size_t key_size);
