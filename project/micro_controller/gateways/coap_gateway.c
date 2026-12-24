#include <stdio.h>
#include <string.h>

#include "coap_gateway.h"
#include "net/af.h"
#include "net/gcoap.h"
#include "net/sock/udp.h"
#include "net/sock/util.h"


#ifndef REMOTE_ENDPOINT
#error "REMOTE_ENDPOINT is missing"
#endif

#define COAP_BTN_PATH   "/btn"
#define COAP_BUF_SIZE   (64U)

static sock_udp_ep_t _remote;
static bool _ready = false;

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