/*
 * Aufgabe 3a: Manuelle CoAP-Anfragen über das serielle Shell-Terminal.
 *
 * Der Befehl akzeptiert GET, POST und PUT. So kann derselbe Client sowohl
 * Sensorressourcen abfragen als auch schreibbare CoAP-Ressourcen bedienen.
 */

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "coap_shell.h"
#include "net/gcoap.h"
#include "net/nanocoap.h"
#include "net/sock/udp.h"
#include "net/sock/util.h"

#define COAP_REQUEST_BUF_SIZE (CONFIG_GCOAP_PDU_BUF_SIZE)
#define COAP_ENDPOINT_MAX     (80U)
#define COAP_PAYLOAD_MAX      (96U)

/* Ein einzelner aktiver Block2-GET wird nacheinander abgearbeitet. */
static char _blockwise_path[CONFIG_NANOCOAP_URI_MAX];
static bool _blockwise_get_active;

static ssize_t _send_request(const sock_udp_ep_t *remote, unsigned method,
                             const char *path, const char *payload,
                             coap_block2_t *block, void *context);

/* Antwort-Callback: gcoap ruft ihn bei einer Antwort, einem Fehler oder Timeout
 * auf. Die Antwortdaten werden direkt im seriellen Terminal ausgegeben. */
static void _coap_response(const gcoap_request_memo_t *memo, coap_pkt_t *pdu,
                           const sock_udp_ep_t *remote)
{
    bool is_blockwise_get = (memo->context == &_blockwise_get_active);

    if (memo->state == GCOAP_MEMO_TIMEOUT) {
        if (is_blockwise_get) {
            _blockwise_get_active = false;
        }
        puts("CoAP: Timeout - keine Antwort erhalten");
        return;
    }
    if (memo->state != GCOAP_MEMO_RESP) {
        if (is_blockwise_get) {
            _blockwise_get_active = false;
        }
        printf("CoAP: Fehler beim Empfang (Zustand %u)\n", memo->state);
        return;
    }

    coap_block2_t block;
    int blockwise = 0;
    if (is_blockwise_get) {
        blockwise = coap_get_block2(pdu, &block);
        if (blockwise < 0) {
            _blockwise_get_active = false;
            puts("CoAP: Ungültige Block2-Option in der Antwort");
            return;
        }
    }

    if (!is_blockwise_get || blockwise != 1 || block.blknum == 0) {
        printf("CoAP: Antwort %u.%02u, %u Byte\n",
               coap_get_code_class(pdu), coap_get_code_detail(pdu),
               (unsigned)pdu->payload_len);
    }
    if (pdu->payload_len > 0) {
        printf("%.*s", (int)pdu->payload_len, (char *)pdu->payload);
    }
    if (!is_blockwise_get || blockwise != 1 || !block.more) {
        putchar('\n');
    }

    /* Bei einer Block2-Antwort den nächsten Teil derselben GET-Antwort
     * anfordern, bis der Server das letzte Paket markiert. */
    if (is_blockwise_get) {
        if (blockwise == 1 && block.more) {
            ++block.blknum;
            ssize_t sent = _send_request(remote, COAP_METHOD_GET,
                                         _blockwise_path, NULL, &block,
                                         &_blockwise_get_active);
            if (sent <= 0) {
                _blockwise_get_active = false;
                puts("CoAP: Nächster Antwortblock konnte nicht angefordert werden");
            }
            return;
        }
        _blockwise_get_active = false;
    }
}

/* Erstellt einen einzelnen Request-Puffer, hängt optional Text-Payload an und
 * übergibt die Anfrage asynchron an gcoap. Ein Block2-Wert wird für die
 * Folgeanfragen auf GET-Antwortblöcke ergänzt. */
static ssize_t _send_request(const sock_udp_ep_t *remote, unsigned method,
                             const char *path, const char *payload,
                             coap_block2_t *block, void *context)
{
    uint8_t buf[COAP_REQUEST_BUF_SIZE];
    coap_pkt_t pdu;
    size_t len;

    if (gcoap_req_init(&pdu, buf, sizeof(buf), method, path) < 0) {
        puts("CoAP: Anfrage konnte nicht initialisiert werden");
        return -1;
    }

    if (block != NULL && coap_opt_add_block2_control(&pdu, block) < 0) {
        puts("CoAP: Block2-Option konnte nicht erstellt werden");
        return -1;
    }

    if (payload != NULL) {
        size_t payload_len = strlen(payload);
        coap_opt_add_format(&pdu, COAP_FORMAT_TEXT);
        len = coap_opt_finish(&pdu, COAP_OPT_FINISH_PAYLOAD);
        if (payload_len > pdu.payload_len) {
            puts("CoAP: Payload passt nicht in den Request-Puffer");
            return -1;
        }
        memcpy(pdu.payload, payload, payload_len);
        len += payload_len;
    }
    else {
        len = coap_opt_finish(&pdu, COAP_OPT_FINISH_NONE);
    }

    return gcoap_req_send(buf, len, remote, NULL, _coap_response, context,
                          GCOAP_SOCKET_TYPE_UNDEF);
}

/* Fügt getrennte Shell-Argumente wieder zu einer Payload zusammen. Damit kann
 * ein Terminalbefehl zum Beispiel "0 255 0 0" als RGB-Werte übergeben. */
static int _join_payload(char *dest, size_t dest_size, int argc, char **argv,
                         int first_payload_arg)
{
    size_t used = 0;

    for (int i = first_payload_arg; i < argc; ++i) {
        int written = snprintf(dest + used, dest_size - used, "%s%s",
                              (i == first_payload_arg) ? "" : " ", argv[i]);
        if (written < 0 || (size_t)written >= dest_size - used) {
            return -1;
        }
        used += (size_t)written;
    }
    return 0;
}

/* Shell-Syntax: coap <get|post|put> <[IPv6%if]:port> <pfad> [payload].
 * Der Port darf entfallen; in diesem Fall wird der Standard-CoAP-Port benutzt. */
int coap_cmd_handler(int argc, char **argv)
{
    if (argc < 4) {
        printf("Verwendung: %s <get|post|put> <[IPv6%%if]:port> <pfad> [payload]\n",
               argv[0]);
        return 1;
    }

    unsigned method;
    if (strcmp(argv[1], "get") == 0) {
        method = COAP_METHOD_GET;
    }
    else if (strcmp(argv[1], "post") == 0) {
        method = COAP_METHOD_POST;
    }
    else if (strcmp(argv[1], "put") == 0) {
        method = COAP_METHOD_PUT;
    }
    else {
        printf("CoAP: Methode '%s' wird nicht unterstützt\n", argv[1]);
        return 1;
    }

    if ((method == COAP_METHOD_GET && argc != 4) ||
        (method != COAP_METHOD_GET && argc < 5)) {
        puts("CoAP: GET benötigt keine Payload; POST und PUT benötigen eine");
        return 1;
    }
    if (method == COAP_METHOD_GET && _blockwise_get_active) {
        puts("CoAP: Bitte zuerst die laufende Block2-Antwort abwarten");
        return 1;
    }

    sock_udp_ep_t remote = { 0 };
    remote.family = AF_INET6;
    char endpoint[COAP_ENDPOINT_MAX];
    int endpoint_len = snprintf(endpoint, sizeof(endpoint), "%s", argv[2]);
    if (endpoint_len < 0 || (size_t)endpoint_len >= sizeof(endpoint)) {
        puts("CoAP: Endpoint ist zu lang");
        return 1;
    }
    if (sock_udp_str2ep(&remote, endpoint) != 0) {
        printf("CoAP: Ungültiger Endpoint '%s'\n", endpoint);
        return 1;
    }
    if (remote.port == 0) {
        remote.port = CONFIG_GCOAP_PORT;
    }

    char payload[COAP_PAYLOAD_MAX];
    const char *payload_ptr = NULL;
    if (argc > 4) {
        if (_join_payload(payload, sizeof(payload), argc, argv, 4) < 0) {
            puts("CoAP: Payload ist zu lang");
            return 1;
        }
        payload_ptr = payload;
    }

    void *context = NULL;
    if (method == COAP_METHOD_GET) {
        size_t path_len = strlen(argv[3]);
        if (path_len >= sizeof(_blockwise_path)) {
            puts("CoAP: URI-Pfad ist zu lang");
            return 1;
        }
        memcpy(_blockwise_path, argv[3], path_len + 1);
        _blockwise_get_active = true;
        context = &_blockwise_get_active;
    }

    ssize_t sent = _send_request(&remote, method, argv[3], payload_ptr,
                                 NULL, context);
    if (sent <= 0) {
        if (method == COAP_METHOD_GET) {
            _blockwise_get_active = false;
        }
        puts("CoAP: Anfrage konnte nicht gesendet werden");
        return 1;
    }

    printf("CoAP: %d Byte an %s, Pfad %s gesendet\n",
           (int)sent, endpoint, argv[3]);
    return 0;
}
