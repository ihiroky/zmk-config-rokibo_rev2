#pragma once

#include <stdint.h>

/* Queues one of the IPS_* commands in dt-bindings/rokibo/display.h. Any thread may call it. */
void ips_command(uint32_t command);
