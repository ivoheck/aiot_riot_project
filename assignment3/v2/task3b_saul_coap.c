/*
 * Aufgabe 3b: Peripherie über SAUL auslesen und als CoAP-Ressourcen anbieten.
 *
 * GET /saul listet alle registrierten SAUL-Geräte samt Messwerten.
 * PUT /saul akzeptiert einen Index und einen bis drei SAUL-Werte.
 * GET /saul mit Payload "read index" liest gezielt einen Registry-Eintrag.
 * PUT /led akzeptiert ebenfalls "saul-index rot gruen blau".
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
#include "net/cord/ep_standalone.h"

#define LED_PAYLOAD_MAX (48U)
#define SAUL_PAYLOAD_MAX (48U)

static ssize_t _saul_write(coap_pkt_t *pdu, uint8_t *buf, size_t len,
                            coap_request_ctx_t *ctx);

/* Formatiert jeweils einen Datensatz und übergibt ihn dem Block2-Slicer.
 * Der Slicer kopiert nur die Bytes des aktuell angeforderten Blocks. */
static int _append_block(coap_pkt_t *pdu, coap_block_slicer_t *slicer,
                         const char *format, ...)
{
    char line[256];
    va_list args;
    va_start(args, format);
    int written = vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    if (written < 0 || (size_t)written >= sizeof(line)) {
        return -1;
    }
    return coap_blockwise_put_bytes_pkt(pdu, slicer, line, (size_t)written);
}

/* Liest jede Registry-Position über SAUL und schreibt die Messwerte als
 * menschenlesbaren Text in eine Block2-Antwort. Der Client fragt Folgeblöcke
 * mit derselben Ressource und dem nächsten Blockindex einzeln ab. */
static ssize_t _saul_get(coap_pkt_t *pdu, uint8_t *buf, size_t len,
                         coap_request_ctx_t *ctx)
{
    (void)ctx;
    coap_block_slicer_t slicer;
    if (coap_block2_init(pdu, &slicer) < 0) {
        return gcoap_response(pdu, buf, len, COAP_CODE_BAD_OPTION);
    }

    gcoap_resp_init(pdu, buf, len, COAP_CODE_CONTENT);
    coap_opt_add_format(pdu, COAP_FORMAT_TEXT);
    if (coap_opt_add_block2(pdu, &slicer, true) < 0) {
        return gcoap_response(pdu, buf, len,
                              COAP_CODE_INTERNAL_SERVER_ERROR);
    }
    ssize_t response_len = coap_opt_finish(pdu, COAP_OPT_FINISH_PAYLOAD);
    if (response_len < 0) {
        return gcoap_response(pdu, buf, len,
                              COAP_CODE_INTERNAL_SERVER_ERROR);
    }
    unsigned index = 0;
    unsigned devices = 0;

    for (saul_reg_t *reg = saul_reg; reg != NULL; reg = reg->next, ++index) {
        phydat_t value;
        int dimensions = saul_reg_read(reg, &value);
        const char *name = (reg->name != NULL) ? reg->name : "unnamed";
        const char *class_name = saul_class_to_str(reg->driver->type);
        ++devices;

        if (dimensions < 0) {
            if (_append_block(pdu, &slicer,
                              "%u %s type=%s read_error=%d\n", index, name,
                              class_name, dimensions) < 0) {
                return gcoap_response(pdu, buf, len,
                                      COAP_CODE_INTERNAL_SERVER_ERROR);
            }
            continue;
        }

        if (_append_block(pdu, &slicer,
                          "%u %s type=%s dim=%d values=", index, name,
                          class_name, dimensions) < 0) {
            return gcoap_response(pdu, buf, len,
                                  COAP_CODE_INTERNAL_SERVER_ERROR);
        }
        for (int axis = 0; axis < dimensions; ++axis) {
            if (_append_block(pdu, &slicer, "%s%d",
                              (axis == 0) ? "" : ",", value.val[axis]) < 0) {
                return gcoap_response(pdu, buf, len,
                                      COAP_CODE_INTERNAL_SERVER_ERROR);
            }
        }
        if (_append_block(pdu, &slicer, " scale=%d unit=%d\n",
                          value.scale, value.unit) < 0) {
            return gcoap_response(pdu, buf, len,
                                  COAP_CODE_INTERNAL_SERVER_ERROR);
        }
    }

    if (devices == 0 &&
        _append_block(pdu, &slicer, "Keine SAUL-Geraete registriert\n") < 0) {
        return gcoap_response(pdu, buf, len, COAP_CODE_INTERNAL_SERVER_ERROR);
    }
    coap_block2_finish(&slicer);
    return pdu->payload - buf;
}

/* Liest eine vorzeichenlose Dezimalzahl aus der Payload. */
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

/* Liest einen einzelnen SAUL-Eintrag für GET /saul/read <index>.
 * Auch GET /saul mit Payload "read <index>" wird hierher geleitet. */
static ssize_t _saul_read(coap_pkt_t *pdu, uint8_t *buf, size_t len,
                          coap_request_ctx_t *ctx)
{
    (void)ctx;
    char payload[SAUL_PAYLOAD_MAX];
    if (pdu->payload_len == 0 || pdu->payload_len >= sizeof(payload) ||
        memchr(pdu->payload, '\0', pdu->payload_len) != NULL) {
        return gcoap_response(pdu, buf, len, COAP_CODE_BAD_REQUEST);
    }
    memcpy(payload, pdu->payload, pdu->payload_len);
    payload[pdu->payload_len] = '\0';

    char *cursor = payload;
    char *end = payload + pdu->payload_len;
    while (cursor < end && isspace((unsigned char)*cursor)) {
        ++cursor;
    }
    if ((size_t)(end - cursor) >= 4 && memcmp(cursor, "read", 4) == 0) {
        cursor += 4;
        if (cursor >= end || !isspace((unsigned char)*cursor)) {
            return gcoap_response(pdu, buf, len, COAP_CODE_BAD_REQUEST);
        }
    }

    unsigned long index;
    if (_parse_uint(&cursor, end, &index) < 0) {
        return gcoap_response(pdu, buf, len, COAP_CODE_BAD_REQUEST);
    }
    while (cursor < end && isspace((unsigned char)*cursor)) {
        ++cursor;
    }
    if (cursor != end || index > INT_MAX) {
        return gcoap_response(pdu, buf, len, COAP_CODE_BAD_REQUEST);
    }

    saul_reg_t *reg = saul_reg_find_nth((int)index);
    if (reg == NULL || reg->driver == NULL) {
        return gcoap_response(pdu, buf, len, COAP_CODE_BAD_REQUEST);
    }

    phydat_t value;
    int dimensions = saul_reg_read(reg, &value);
    if (dimensions <= 0) {
        return gcoap_response(pdu, buf, len,
                              COAP_CODE_INTERNAL_SERVER_ERROR);
    }

    char body[256];
    size_t used = 0;
    const char *name = (reg->name != NULL) ? reg->name : "unnamed";
    const char *class_name = saul_class_to_str(reg->driver->type);
    int written = snprintf(body, sizeof(body),
                           "%lu %s type=%s dim=%d values=",
                           index, name, class_name, dimensions);
    if (written < 0 || (size_t)written >= sizeof(body)) {
        return gcoap_response(pdu, buf, len,
                              COAP_CODE_INTERNAL_SERVER_ERROR);
    }
    used = (size_t)written;

    for (int axis = 0; axis < dimensions; ++axis) {
        written = snprintf(body + used, sizeof(body) - used, "%s%d",
                           (axis == 0) ? "" : ",", value.val[axis]);
        if (written < 0 || (size_t)written >= sizeof(body) - used) {
            return gcoap_response(pdu, buf, len,
                                  COAP_CODE_INTERNAL_SERVER_ERROR);
        }
        used += (size_t)written;
    }
    written = snprintf(body + used, sizeof(body) - used,
                       " scale=%d unit=%d\n", value.scale, value.unit);
    if (written < 0 || (size_t)written >= sizeof(body) - used) {
        return gcoap_response(pdu, buf, len,
                              COAP_CODE_INTERNAL_SERVER_ERROR);
    }
    used += (size_t)written;

    gcoap_resp_init(pdu, buf, len, COAP_CODE_CONTENT);
    coap_opt_add_format(pdu, COAP_FORMAT_TEXT);
    ssize_t response_len = coap_opt_finish(pdu, COAP_OPT_FINISH_PAYLOAD);
    if (response_len < 0 || used > pdu->payload_len) {
        return gcoap_response(pdu, buf, len,
                              COAP_CODE_INTERNAL_SERVER_ERROR);
    }
    memcpy(pdu->payload, body, used);
    return response_len + used;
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
/*
static ssize_t _saul_read(coap_pkt_t *pdu, uint8_t *buf, size_t len,
                         coap_request_ctx_t *ctx)
{
    (void)ctx;
    gcoap_resp_init(pdu, buf, len, COAP_CODE_CONTENT);
    coap_opt_add_format(pdu, COAP_FORMAT_TEXT);
    size_t response_len = coap_opt_finish(pdu, COAP_OPT_FINISH_PAYLOAD);
    size_t capacity = pdu->payload_len;
    size_t used = 0;
    unsigned index = 0;

    if (index == 0) {
        index = 1;
    }

    used += snprintf((char *)pdu->payload + used, capacity - used,
                     "SAUL read not implemented\n");

    return response_len + used;
}*/

static ssize_t _saul_write(coap_pkt_t *pdu, uint8_t *buf, size_t len,
                         coap_request_ctx_t *ctx)
{
    (void)ctx;
    char payload[SAUL_PAYLOAD_MAX];
    if (pdu->payload_len == 0 || pdu->payload_len >= sizeof(payload) ||
        memchr(pdu->payload, '\0', pdu->payload_len) != NULL) {
        return gcoap_response(pdu, buf, len, COAP_CODE_BAD_REQUEST);
    }
    memcpy(payload, pdu->payload, pdu->payload_len);
    payload[pdu->payload_len] = '\0';

    char *cursor = payload;
    char *end = payload + pdu->payload_len;

    /* "write" ist optionaler Payload-Text; die URI bleibt /saul. */
    while (cursor < end && isspace((unsigned char)*cursor)) {
        ++cursor;
    }
    if ((size_t)(end - cursor) >= 5 && memcmp(cursor, "write", 5) == 0) {
        cursor += 5;
        if (cursor >= end || !isspace((unsigned char)*cursor)) {
            return gcoap_response(pdu, buf, len, COAP_CODE_BAD_REQUEST);
        }
    }
    while (cursor < end && isspace((unsigned char)*cursor)) {
        ++cursor;
    }

    /* Ein Wert (Index + Wert) oder bis zu drei Werte für mehrdimensionale
     * SAUL-Aktuatoren. */
    unsigned long values[4];
    unsigned count = 0;
    while (cursor < end && count < ARRAY_SIZE(values)) {
        if (_parse_uint(&cursor, end, &values[count]) < 0) {
            return gcoap_response(pdu, buf, len, COAP_CODE_BAD_REQUEST);
        }
        ++count;
        while (cursor < end && isspace((unsigned char)*cursor)) {
            ++cursor;
        }
    }
    if (cursor != end || count < 2 || values[0] > INT_MAX) {
        return gcoap_response(pdu, buf, len, COAP_CODE_BAD_REQUEST);
    }

    saul_reg_t *saul_idx = saul_reg_find_nth((int)values[0]);
    if (saul_idx == NULL || saul_idx->driver == NULL) {
        return gcoap_response(pdu, buf, len, COAP_CODE_BAD_REQUEST);
    }

    phydat_t data = {
        .val = { 0 },
        .unit = UNIT_NONE,
        .scale = 0
    };

    for (unsigned i = 1; i < count; ++i) {
        if (values[i] > INT16_MAX) {
            return gcoap_response(pdu, buf, len, COAP_CODE_BAD_REQUEST);
        }
        data.val[i - 1] = (int16_t)values[i];
    }

    if (saul_idx->driver->type == SAUL_ACT_LED_RGB) {
        for (unsigned i = 1; i < count; ++i) {
            if (values[i] > UINT8_MAX) {
                return gcoap_response(pdu, buf, len, COAP_CODE_BAD_REQUEST);
            }
        }
    }

    if (saul_reg_write(saul_idx, &data) <= 0) {
        return gcoap_response(pdu, buf, len,
                              COAP_CODE_INTERNAL_SERVER_ERROR);
    }
    return gcoap_response(pdu, buf, len, COAP_CODE_CHANGED);
}

/* Ein einzelner Handler verarbeitet beide Methoden der /saul-Ressource.
 * So kann gcoap nicht an einem doppelten Pfad mit nur GET vorbeimatchen. */
static ssize_t _saul_handler(coap_pkt_t *pdu, uint8_t *buf, size_t len,
                             coap_request_ctx_t *ctx)
{
    if (coap_get_method(pdu) == COAP_METHOD_GET) {
        if (pdu->payload_len > 0) {
            return _saul_read(pdu, buf, len, ctx);
        }
        return _saul_get(pdu, buf, len, ctx);
    }
    if (coap_get_method(pdu) == COAP_METHOD_PUT) {
        return _saul_write(pdu, buf, len, ctx);
    }
    return gcoap_response(pdu, buf, len, COAP_CODE_METHOD_NOT_ALLOWED);
}

static void _on_ep_event(cord_ep_standalone_event_t event)
{
    switch (event) {
        case CORD_EP_REGISTERED:
            puts("RD endpoint event: now registered with a RD");
            break;
        case CORD_EP_DEREGISTERED:
            puts("RD endpoint event: dropped client registration");
            break;
        case CORD_EP_UPDATED:
            puts("RD endpoint event: successfully updated client registration");
            break;
    }
}

/* Die Ressourcen sind alphabetisch sortiert, wie es gcoap erwartet. */
static const coap_resource_t _resources[] = {
    { "/led", COAP_PUT, _led_put, NULL },
    { "/saul", COAP_GET | COAP_PUT, _saul_handler, NULL },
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
    cord_ep_standalone_reg_cb(_on_ep_event);
}
