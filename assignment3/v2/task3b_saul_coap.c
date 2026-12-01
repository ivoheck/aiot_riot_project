/*
 * Aufgabe 3b: Peripherie über SAUL auslesen und als CoAP-Ressourcen anbieten.
 *
 * GET /saul listet alle registrierten SAUL-Geräte samt Messwerten.
 * PUT /led akzeptiert "saul-index rot gruen blau" und schreibt ausschließlich
 * in einen als RGB-LED klassifizierten SAUL-Aktuator.
 */

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "net/gcoap.h"
#include "saul.h"
#include "saul_reg.h"

#define LED_PAYLOAD_MAX (48U)

/* Ergänzt ein Textfragment nur dann, wenn noch genügend Platz im CoAP-Payload
 * frei ist. Ein zu großer Messwertkatalog wird ausdrücklich als Fehler gemeldet. */
static int _append(char *buf, size_t capacity, size_t *used,
                   const char *format, ...)
{
    va_list args;
    va_start(args, format);
    int written = vsnprintf(buf + *used, capacity - *used, format, args);
    va_end(args);
    if (written < 0 || (size_t)written >= capacity - *used) {
        return -1;
    }
    *used += (size_t)written;
    return 0;
}

/* Liest jede Registry-Position über SAUL und schreibt die Messwerte als
 * menschenlesbaren Text in die Antwort. Werte und scale/unit bleiben erhalten. */
static ssize_t _saul_get(coap_pkt_t *pdu, uint8_t *buf, size_t len,
                         coap_request_ctx_t *ctx)
{
    (void)ctx;
    gcoap_resp_init(pdu, buf, len, COAP_CODE_CONTENT);
    coap_opt_add_format(pdu, COAP_FORMAT_TEXT);
    size_t response_len = coap_opt_finish(pdu, COAP_OPT_FINISH_PAYLOAD);
    size_t capacity = pdu->payload_len;
    size_t used = 0;
    unsigned index = 0;

    for (saul_reg_t *reg = saul_reg; reg != NULL; reg = reg->next, ++index) {
        phydat_t value;
        int dimensions = saul_reg_read(reg, &value);
        const char *name = (reg->name != NULL) ? reg->name : "unnamed";
        const char *class_name = saul_class_to_str(reg->driver->type);

        if (dimensions < 0) {
            if (_append((char *)pdu->payload, capacity, &used,
                        "%u %s type=%s read_error=%d\n", index, name,
                        class_name, dimensions) < 0) {
                return gcoap_response(pdu, buf, len,
                                      COAP_CODE_INTERNAL_SERVER_ERROR);
            }
            continue;
        }

        if (_append((char *)pdu->payload, capacity, &used,
                    "%u %s type=%s dim=%d values=", index, name,
                    class_name, dimensions) < 0) {
            return gcoap_response(pdu, buf, len,
                                  COAP_CODE_INTERNAL_SERVER_ERROR);
        }
        for (int axis = 0; axis < dimensions; ++axis) {
            if (_append((char *)pdu->payload, capacity, &used, "%s%d",
                        (axis == 0) ? "" : ",", value.val[axis]) < 0) {
                return gcoap_response(pdu, buf, len,
                                      COAP_CODE_INTERNAL_SERVER_ERROR);
            }
        }
        if (_append((char *)pdu->payload, capacity, &used,
                    " scale=%d unit=%d\n", value.scale, value.unit) < 0) {
            return gcoap_response(pdu, buf, len,
                                  COAP_CODE_INTERNAL_SERVER_ERROR);
        }
    }

    if (used == 0 && _append((char *)pdu->payload, capacity, &used,
                             "Keine SAUL-Geraete registriert\n") < 0) {
        return gcoap_response(pdu, buf, len, COAP_CODE_INTERNAL_SERVER_ERROR);
    }
    return response_len + used;
}

/* Liest genau vier dezimale Zahlen aus der PUT-Payload, ohne fehlende oder
 * zusätzliche Werte sowie Werte außerhalb des erlaubten RGB-Bereichs zuzulassen. */
static int _parse_uint(char **cursor, char *end, unsigned long *value)
{
    while (*cursor < end && isspace((unsigned char)**cursor)) {
        ++*cursor;
    }
    if (*cursor >= end || !isdigit((unsigned char)**cursor)) {
        return -1;
    }

    errno = 0;
    char *next;
    unsigned long parsed = strtoul(*cursor, &next, 10);
    if (errno == ERANGE || next == *cursor || next > end) {
        return -1;
    }
    *cursor = next;
    *value = parsed;
    return 0;
}

/* PUT /led ändert einen RGB-Aktuator anhand seines Index aus GET /saul.
 * Andere SAUL-Geräte werden abgewiesen, bevor ein Schreibzugriff erfolgt. */
static ssize_t _led_put(coap_pkt_t *pdu, uint8_t *buf, size_t len,
                        coap_request_ctx_t *ctx)
{
    (void)ctx;
    char payload[LED_PAYLOAD_MAX];
    if (pdu->payload_len == 0 || pdu->payload_len >= sizeof(payload) ||
        memchr(pdu->payload, '\0', pdu->payload_len) != NULL) {
        return gcoap_response(pdu, buf, len, COAP_CODE_BAD_REQUEST);
    }
    memcpy(payload, pdu->payload, pdu->payload_len);
    payload[pdu->payload_len] = '\0';

    char *cursor = payload;
    char *end = payload + pdu->payload_len;
    unsigned long values[4];
    for (unsigned i = 0; i < 4; ++i) {
        if (_parse_uint(&cursor, end, &values[i]) < 0) {
            return gcoap_response(pdu, buf, len, COAP_CODE_BAD_REQUEST);
        }
    }
    while (cursor < end && isspace((unsigned char)*cursor)) {
        ++cursor;
    }
    if (cursor != end || values[0] > INT_MAX ||
        values[1] > UINT8_MAX || values[2] > UINT8_MAX ||
        values[3] > UINT8_MAX) {
        return gcoap_response(pdu, buf, len, COAP_CODE_BAD_REQUEST);
    }

    saul_reg_t *led = saul_reg_find_nth((int)values[0]);
    if (led == NULL || led->driver == NULL ||
        led->driver->type != SAUL_ACT_LED_RGB) {
        return gcoap_response(pdu, buf, len, COAP_CODE_BAD_REQUEST);
    }

    phydat_t color = {
        .val = { (int16_t)values[1], (int16_t)values[2], (int16_t)values[3] },
        .unit = UNIT_NONE,
        .scale = 0
    };
    if (saul_reg_write(led, &color) != 3) {
        return gcoap_response(pdu, buf, len,
                              COAP_CODE_INTERNAL_SERVER_ERROR);
    }
    return gcoap_response(pdu, buf, len, COAP_CODE_CHANGED);
}

/* Die Ressourcen sind alphabetisch sortiert, wie es gcoap erwartet. */
static const coap_resource_t _resources[] = {
    { "/led", COAP_PUT, _led_put, NULL },
    { "/saul", COAP_GET, _saul_get, NULL },
};

static gcoap_listener_t _listener = {
    .resources = _resources,
    .resources_len = ARRAY_SIZE(_resources),
    .request_matcher = NULL,
    .tl_type = GCOAP_SOCKET_TYPE_UNDEF,
    .next = NULL,
};

void saul_coap_init(void)
{
    gcoap_register_listener(&_listener);
}
