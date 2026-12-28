#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "actors/led.h"
#include "coap_listener.h"
#include "net/af.h"
#include "net/gcoap.h"
#include "net/sock/udp.h"
#include "net/sock/util.h"

#define COAP_LED_PATH   "/led"
#define COAP_LED_RED_PATH   "/ledred"
#define COAP_LED_GREEN_PATH "/ledgreen"
#define COAP_LED_BLUE_PATH  "/ledblue"
#define COAP_LED_PAYLOAD_MAX (32U)

static ssize_t _led_rgb_put(coap_pkt_t *pdu, uint8_t *buf, size_t len,
                            coap_request_ctx_t *ctx);
static ssize_t _led_red_put(coap_pkt_t *pdu, uint8_t *buf, size_t len,
                            coap_request_ctx_t *ctx);
static ssize_t _led_green_put(coap_pkt_t *pdu, uint8_t *buf, size_t len,
                              coap_request_ctx_t *ctx);
static ssize_t _led_blue_put(coap_pkt_t *pdu, uint8_t *buf, size_t len,
                             coap_request_ctx_t *ctx);

static int _parse_rgb(const coap_pkt_t *pdu, uint8_t rgb[3])
{
    char payload[COAP_LED_PAYLOAD_MAX];
    if (pdu->payload_len == 0 || pdu->payload_len >= sizeof(payload) ||
        memchr(pdu->payload, '\0', pdu->payload_len) != NULL) {
        return -1;
    }
    memcpy(payload, pdu->payload, pdu->payload_len);
    payload[pdu->payload_len] = '\0';

    char *cursor = payload;
    char *end = payload + pdu->payload_len;
    for (unsigned i = 0; i < 3; ++i) {
        while (cursor < end && isspace((unsigned char)*cursor)) {
            ++cursor;
        }
        if (cursor >= end || *cursor < '0' || *cursor > '9') {
            return -1;
        }

        errno = 0;
        char *next;
        unsigned long value = strtoul(cursor, &next, 10);
        if (errno == ERANGE || next == cursor || next > end ||
            value > UINT8_MAX) {
            return -1;
        }
        rgb[i] = (uint8_t)value;
        cursor = next;
    }
    while (cursor < end && isspace((unsigned char)*cursor)) {
        ++cursor;
    }
    return (cursor == end) ? 0 : -1;
}

static ssize_t _set_color(coap_pkt_t *pdu, uint8_t *buf, size_t len,
                          uint8_t red, uint8_t green, uint8_t blue)
{
    if (led_set_rgb(red, green, blue) < 0) {
        return gcoap_response(pdu, buf, len,
                              COAP_CODE_INTERNAL_SERVER_ERROR);
    }
    return gcoap_response(pdu, buf, len, COAP_CODE_CHANGED);
}

static ssize_t _led_rgb_put(coap_pkt_t *pdu, uint8_t *buf, size_t len,
                            coap_request_ctx_t *ctx)
{
    (void)ctx;
    uint8_t rgb[3];
    if (_parse_rgb(pdu, rgb) < 0) {
        return gcoap_response(pdu, buf, len, COAP_CODE_BAD_REQUEST);
    }
    return _set_color(pdu, buf, len, rgb[0], rgb[1], rgb[2]);
}

static ssize_t _led_red_put(coap_pkt_t *pdu, uint8_t *buf, size_t len,
                            coap_request_ctx_t *ctx)
{
    (void)ctx;
    if (pdu->payload_len != 0) {
        return gcoap_response(pdu, buf, len, COAP_CODE_BAD_REQUEST);
    }
    return _set_color(pdu, buf, len, UINT8_MAX, 0, 0);
}

static ssize_t _led_green_put(coap_pkt_t *pdu, uint8_t *buf, size_t len,
                              coap_request_ctx_t *ctx)
{
    (void)ctx;
    if (pdu->payload_len != 0) {
        return gcoap_response(pdu, buf, len, COAP_CODE_BAD_REQUEST);
    }
    return _set_color(pdu, buf, len, 0, UINT8_MAX, 0);
}

static ssize_t _led_blue_put(coap_pkt_t *pdu, uint8_t *buf, size_t len,
                             coap_request_ctx_t *ctx)
{
    (void)ctx;
    if (pdu->payload_len != 0) {
        return gcoap_response(pdu, buf, len, COAP_CODE_BAD_REQUEST);
    }
    return _set_color(pdu, buf, len, 0, 0, UINT8_MAX);
}

static const coap_resource_t _led_resources[] = {
    { COAP_LED_PATH, COAP_PUT, _led_rgb_put, NULL },
    { COAP_LED_BLUE_PATH, COAP_PUT, _led_blue_put, NULL },
    { COAP_LED_GREEN_PATH, COAP_PUT, _led_green_put, NULL },
    { COAP_LED_RED_PATH, COAP_PUT, _led_red_put, NULL },
};

static gcoap_listener_t _led_listener = {
    .resources = _led_resources,
    .resources_len = ARRAY_SIZE(_led_resources),
    .request_matcher = NULL,
    .tl_type = GCOAP_SOCKET_TYPE_UNDEF,
    .next = NULL,
};

int coap_listener_init(void)
{
    gcoap_register_listener(&_led_listener);
    return 0;
}