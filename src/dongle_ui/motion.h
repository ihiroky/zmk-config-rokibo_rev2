#pragma once

#include <stdint.h>

#define MOTION_LIMIT 9999

/* The trackball movement in the latest screen update that had any, as X and Y within
 * ±MOTION_LIMIT. It is kept briefly so that it can be read, then returns to zero. */
extern int dongle_motion[2];

/* Call on every screen update, so that movement does not pile up while it is not shown. */
void dongle_motion_tick(int64_t now);
