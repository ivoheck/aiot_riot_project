#pragma once

#include <stdint.h>

/* Reads REMOTE_ENDPOINT from the build flags. Returns 0, or -1 on error. */
int coap_gw_init(void);

/* Sends an empty confirmable POST /btn. Returns 0, or -1 on error. */
int coap_gw_notify_button(void);

/* Sends one gyro sample as a non-confirmable POST /gyro (no acknowledgement,
 * no retransmission). Payload: sequence number, x, y, z as little-endian
 * 16-bit values. Returns 0, or -1 on error. */
int coap_gw_send_gyro(uint16_t seq, int16_t x, int16_t y, int16_t z);
