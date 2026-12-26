#pragma once

#include <stdbool.h>

/* Lights the display at the saved brightness. Every function belongs to the display queue. */
void ips_backlight_start(void);
bool ips_backlight_lit(void);
/* Lights the display or turns it off, along with the panel's pixels. */
void ips_backlight_set_lit(bool lit);
/* The user's saved choice. While off, the display only lights for the logo at startup and for a
 * while after a page or brightness control, and typing does not light it or keep it lit. */
bool ips_backlight_switched_on(void);
/* Turns the display on or off at the user's request and remembers the choice. */
void ips_backlight_switch(bool on);
/* Lights the display, moves this many brightness steps and saves the result.
 * Returns the new percentage, or a negative error code. */
int ips_backlight_step(unsigned int steps);
