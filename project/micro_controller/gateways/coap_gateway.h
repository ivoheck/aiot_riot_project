#pragma once


/* Reads REMOTE_ENDPOINT from the build flags. Returns 0, or -1 on error. */
int coap_gw_init(void);
int coap_gw_notify_button(void);