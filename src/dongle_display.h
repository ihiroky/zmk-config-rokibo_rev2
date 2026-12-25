#pragma once

#include <stdint.h>

/* Queues one of the IPS_* commands in dt-bindings/rokibo/display.h. */
void dongle_display_command(uint32_t command);
