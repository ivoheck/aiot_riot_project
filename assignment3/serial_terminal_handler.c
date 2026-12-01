//Program shell command handlers that allow to manually issue CoAP requests via
//the serial terminal of the IoT node (see the gcoap example).

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "net/gcoap.h"
#include "net/sock/udp.h"
#include "net/sock/util.h"
#include "shell.h"

#define COAP_BUF_SIZE   (128U)
#define DEFAULT_PORT    (5683U)


/* Wird asynchron aufgerufen, wenn eine Antwort eingeht oder ein Timeout auftritt */
static void _resp_handler(const gcoap_request_memo_t *memo, coap_pkt_t *pdu,
                          const sock_udp_ep_t *remote)
{
    (void)remote;

    if (memo->state == GCOAP_MEMO_TIMEOUT) {
        printf("coap: Timeout - keine Antwort erhalten\n");
        return;
    }
    if (memo->state == GCOAP_MEMO_ERR) {
        printf("coap: Fehler beim Empfangen der Antwort\n");
        return;
    }

    printf("coap: Antwort-Code %u.%02u (%u Bytes)\n",
           coap_get_code_class(pdu),
           coap_get_code_detail(pdu),
           pdu->payload_len);

    if (pdu->payload_len > 0) {
        printf("Payload: %.*s\n", pdu->payload_len, (char *)pdu->payload);
    }
}

/* Baut das CoAP-Paket zusammen und sendet es ab */
static size_t _send_coap_req(const sock_udp_ep_t *remote, unsigned method,
                             const char *uri_path, const char *payload)
{
    uint8_t buf[COAP_BUF_SIZE];
    coap_pkt_t pdu;
    size_t len;

    /* CoAP-Header und URI-Pfad initialisieren */
    if (gcoap_req_init(&pdu, buf, COAP_BUF_SIZE, method, uri_path) < 0) {
        printf("coap: Initialisierung der Anfrage fehlgeschlagen\n");
        return 0;
    }

    if (payload != NULL) {
        /* Content-Format setzen und Optionen abschließen */
        coap_opt_add_format(&pdu, COAP_FORMAT_TEXT);
        len = coap_opt_finish(&pdu, COAP_OPT_FINISH_PAYLOAD);

        size_t payload_len = strlen(payload);
        if (payload_len > pdu.payload_len) {
            printf("coap: Payload ist zu groß für den Puffer\n");
            return 0;
        }
        memcpy(pdu.payload, payload, payload_len);
        len += payload_len;
    }
    else {
        len = coap_opt_finish(&pdu, COAP_OPT_FINISH_NONE);
    }

    /* Paket an gcoap übergeben und Callback registrieren */
    return gcoap_req_send(buf, len, remote, NULL, _resp_handler, NULL,
                          GCOAP_SOCKET_TYPE_UNDEF);
}


static int _coap_cmd(int argc, char **argv)
{
    /* Erwartetes Format: coap <get|post> <adresse> <port> <pfad> [payload] */
    if (argc < 5) {
        printf("Verwendung: %s <get|post> <adresse> <port> <pfad> [payload]\n", argv[0]);
        return 1;
    }

    // Methode bestimmen
    unsigned method;
    if (strcmp(argv[1], "get") == 0) {
        method = COAP_METHOD_GET;
    }
    else if (strcmp(argv[1], "post") == 0) {
        method = COAP_METHOD_POST;
    }
    else {
        printf("coap: Nicht unterstützte Methode '%s'\n", argv[1]);
        return 1;
    }

    //IPv6 Socket vorbereiten
    sock_udp_ep_t remote;
    memset(&remote, 0, sizeof(remote));
    remote.family = AF_INET6;

    /* IPv6-Adresse + Port parsen (inkl. Interface-Zone wie z. B. fe80::1%tap0) */
    char addr_port[64];
    // IPv6-Adresse und Port zusammenfügen, um sie an net_utils_str2ep zu übergeben
    snprintf(addr_port, sizeof(addr_port), "[%s]:%s", argv[2], argv[3]);
    // Adresse und Port in sock_udp_ep_t-Struktur umwandeln und prüfen
    if (sock_udp_str2ep(&remote, addr_port) != 0) {
        printf("coap: Ungültige Adresse oder Port '%s'\n", addr_port);
        return 1;
    }
    // Port auf Standardwert setzen, falls nicht angegeben
    if (remote.port == 0) {
        remote.port = DEFAULT_PORT;
    }
    // Pfad und optionalen Payload aus den Argumenten extrahieren
    const char *path = argv[4];
    const char *payload = (argc >= 6) ? argv[5] : NULL;

    // CoAP-Anfrage senden
    size_t sent = _send_coap_req(&remote, method, path, payload);
    if (sent == 0) {
        printf("coap: Senden fehlgeschlagen\n");
        return 1;
    }
    // Erfolgreich gesendet ausgeben
    printf("coap: %u Bytes an [%s]:%u gesendet\n",
           (unsigned)sent, argv[2], remote.port);
    return 0;
}   


static ssize_t _hello_handler(coap_pkt_t *pdu, uint8_t *buf, size_t len,
                              coap_request_ctx_t *ctx)
{
    (void)ctx;

    const char *msg = "Hello RIOT!";
    size_t msg_len = strlen(msg);

    if (msg_len > pdu->payload_len) {
        gcoap_resp_init(pdu, buf, len, COAP_CODE_INTERNAL_SERVER_ERROR);
        return coap_opt_finish(pdu, COAP_OPT_FINISH_NONE);
    }

    gcoap_resp_init(pdu, buf, len, COAP_CODE_CONTENT);
    coap_opt_add_format(pdu, COAP_FORMAT_TEXT);
    size_t resp_len = coap_opt_finish(pdu, COAP_OPT_FINISH_PAYLOAD);

    memcpy(pdu->payload, msg, msg_len);
    return resp_len + msg_len;
}

static const coap_resource_t _resources[] = {
    { "/hello", COAP_GET, _hello_handler, NULL },
};

static gcoap_listener_t _listener = {
    .resources = &_resources[0],
    .resources_len = ARRAY_SIZE(_resources),
    .request_matcher = NULL,
    .tl_type = GCOAP_SOCKET_TYPE_UNDEF,
    .next = NULL,
};


/* Shell-Befehle registrieren */
static const shell_command_t shell_commands[] = {
    { "coap", "CoAP-Anfragen über UDP senden", _coap_cmd },
    { NULL, NULL, NULL }
};

int main(void)
{
    gcoap_register_listener(&_listener);
    char line_buf[SHELL_DEFAULT_BUFSIZE];
    shell_run(shell_commands, line_buf, SHELL_DEFAULT_BUFSIZE);
    return 0;
}