#pragma once

#include <stdint.h>

/* Find the board's SAUL RGB actuator. Returns 0 when available. */
int led_init(void);

/* Set RGB channel values in the range 0..255. Returns 0 on success. */
int led_set_rgb(uint8_t red, uint8_t green, uint8_t blue);