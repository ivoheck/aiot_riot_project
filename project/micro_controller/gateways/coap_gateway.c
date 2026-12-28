#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "actors/led.h"
#include "coap_gateway.h"
#include "net/af.h"
#include "net/gcoap.h"
#include "net/sock/udp.h"
#include "net/sock/util.h"


#ifndef REMOTE_ENDPOINT
#error "REMOTE_ENDPOINT is missing"
#endif

#define COAP_BTN_PATH   "/btn"
#define COAP_GYRO_PATH  "/gyro"
#define COAP_LED_PATH   "/led"
#define COAP_LED_RED_PATH   "/ledred"
#define COAP_LED_GREEN_PATH "/ledgreen"
#define COAP_LED_BLUE_PATH  "/ledblue"
#define COAP_BUF_SIZE   (64U)
#define COAP_GYRO_PAYLOAD_LEN   (8U)
#define COAP_LED_PAYLOAD_MAX (32U)

static sock_udp_ep_t _remote;
static bool _ready = false;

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

static void _resp_handler(const gcoap_request_memo_t *memo, coap_pkt_t *pdu,
                          const sock_udp_ep_t *remote)
{
    (void)remote;

    if (memo->state == GCOAP_MEMO_TIMEOUT) {
        puts("coap_gw: timeout");
        return;
    }
    if (memo->state != GCOAP_MEMO_RESP || pdu == NULL) {
        printf("coap_gw: receive error (state %u)\n",
               (unsigned)memo->state);
        return;
    }
        printf("coap_gw: response %u.%02u\n", coap_get_code_class(pdu),
           coap_get_code_detail(pdu));
}

int coap_gw_init(void)
{
    memset(&_remote, 0, sizeof(_remote));

    if (sock_udp_str2ep(&_remote, REMOTE_ENDPOINT) != 0) {
        puts("coap_gw: invalid endpoint");
        return -1;
    }

    _ready = true;
    gcoap_register_listener(&_led_listener);
    return 0;
}

int coap_gw_notify_button(void)
{
    if (!_ready) {
        return -1;
    }

    uint8_t buf[COAP_BUF_SIZE];
    coap_pkt_t pdu;

    /* gcoap_req_init already marks the message as confirmable (CON). */
    gcoap_req_init(&pdu, buf, sizeof(buf), COAP_POST, COAP_BTN_PATH);

    size_t len = coap_opt_finish(&pdu, COAP_OPT_FINISH_NONE);
    ssize_t sent = gcoap_req_send(buf, len, &_remote, NULL, _resp_handler,
                                  NULL, GCOAP_SOCKET_TYPE_UNDEF);

    return (sent > 0) ? 0 : -1;
}

int coap_gw_send_gyro(uint16_t seq, int16_t x, int16_t y, int16_t z)
{
    if (!_ready) {
        return -1;
    }

    uint8_t buf[COAP_BUF_SIZE];
    coap_pkt_t pdu;

    if (gcoap_req_init(&pdu, buf, sizeof(buf), COAP_POST, COAP_GYRO_PATH) < 0) {
        return -1;
    }
    /* Non-confirmable: no acknowledgement, no retransmission, and with no
     * response handler gcoap keeps no state for this message. */
    coap_pkt_set_type(&pdu, COAP_TYPE_NON);

    ssize_t len = coap_opt_finish(&pdu, COAP_OPT_FINISH_PAYLOAD);
    if (len < 0 || pdu.payload_len < COAP_GYRO_PAYLOAD_LEN) {
        return -1;
    }

    /* 8 bytes, little-endian: sequence number, then x, y, z. */
    uint8_t *p = pdu.payload;
    *p++ = seq & 0xff;
    *p++ = seq >> 8;
    *p++ = x & 0xff;
    *p++ = (x >> 8) & 0xff;
    *p++ = y & 0xff;
    *p++ = (y >> 8) & 0xff;
    *p++ = z & 0xff;
    *p++ = (z >> 8) & 0xff;

    ssize_t sent = gcoap_req_send(buf, len + COAP_GYRO_PAYLOAD_LEN, &_remote,
                                  NULL, NULL, NULL, GCOAP_SOCKET_TYPE_UNDEF);

    return (sent > 0) ? 0 : -1;
}
