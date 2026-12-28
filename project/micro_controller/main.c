#include <stdbool.h>
#include <stdio.h>

#include "board.h"
#include "event.h"
#include "actors/led.h"
#include "gateways/coap_gateway.h"
#include "coap/coap_listener.h"
#include "periph/gpio.h"
#include "sensors/gyro_sampler.h"
#include "ztimer.h"

#define DEBOUNCE_MS     (20U)
#define LONG_PRESS_MS   (300U)

typedef enum {
    BTN_IDLE = 0,
    BTN_DEBOUNCE_PRESS,
    BTN_WAIT_LONG,
    BTN_LONG_ACTIVE,
    BTN_DEBOUNCE_RELEASE_SHORT,
    BTN_DEBOUNCE_RELEASE_LONG,
} btn_state_t;

static event_queue_t _queue;
static btn_state_t _state = BTN_IDLE;

static void _on_edge_ev(event_t *ev);
static void _on_timer_ev(event_t *ev);

static event_t _ev_edge = { .handler = _on_edge_ev };
static event_t _ev_timer = { .handler = _on_timer_ev };

static void _timer_cb(void *arg)
{
    (void)arg;
    event_post(&_queue, &_ev_timer);
}

static ztimer_t _timer = { .callback = _timer_cb };

static void _btn_isr(void *arg)
{
    (void)arg;
    event_post(&_queue, &_ev_edge);
}

static void _send_short_press_call(void)
{
    puts("CALL: short_press");
    if (coap_gw_notify_button() < 0) {
        puts("coap_gw: send failed");
    }
}

static void _send_long_press_start_call(void)
{
    puts("CALL: long_press_start");
    gyro_sampler_start();
}

static void _send_long_press_end_call(void)
{
    puts("CALL: long_press_end");
    gyro_sampler_stop();
}

static bool _is_down(void)
{
    return !gpio_read(BTN0_PIN);
}

static void _on_edge_ev(event_t *ev)
{
    (void)ev;
    bool down = _is_down();

    switch (_state) {
        case BTN_IDLE:
            if (down) {
                _state = BTN_DEBOUNCE_PRESS;
                ztimer_set(ZTIMER_MSEC, &_timer, DEBOUNCE_MS);
            }
            break;

        case BTN_WAIT_LONG:
            if (!down) {
                _state = BTN_DEBOUNCE_RELEASE_SHORT;
                ztimer_set(ZTIMER_MSEC, &_timer, DEBOUNCE_MS);
            }
            break;

        case BTN_LONG_ACTIVE:
            if (!down) {
                _state = BTN_DEBOUNCE_RELEASE_LONG;
                ztimer_set(ZTIMER_MSEC, &_timer, DEBOUNCE_MS);
            }
            break;

        default:
            break;
    }
}

static void _on_timer_ev(event_t *ev)
{
    (void)ev;
    bool down = _is_down();

    switch (_state) {
        case BTN_DEBOUNCE_PRESS:
            if (down) {
                _state = BTN_WAIT_LONG;
                ztimer_set(ZTIMER_MSEC, &_timer, LONG_PRESS_MS);
            } else {
                _state = BTN_IDLE;
            }
            break;

        case BTN_WAIT_LONG:
            if (down) {
                _state = BTN_LONG_ACTIVE;
                _send_long_press_start_call();
            } else {
                _send_short_press_call();
                _state = BTN_IDLE;
            }
            break;

        case BTN_DEBOUNCE_RELEASE_SHORT:
            if (!down) {
                ztimer_remove(ZTIMER_MSEC, &_timer);
                _send_short_press_call();
                _state = BTN_IDLE;
            } else {
                _state = BTN_WAIT_LONG;
            }
            break;

        case BTN_DEBOUNCE_RELEASE_LONG:
            if (!down) {
                ztimer_remove(ZTIMER_MSEC, &_timer);
                _send_long_press_end_call();
                _state = BTN_IDLE;
            } else {
                _state = BTN_LONG_ACTIVE;
            }
            break;

        default:
            _state = BTN_IDLE;
            break;
    }
}

int main(void)
{
    event_queue_init(&_queue);

    if (gpio_init_int(BTN0_PIN, BTN0_MODE, GPIO_BOTH, _btn_isr, NULL) < 0) {
        puts("Button initialization failed");
        return 1;
    }

    if (coap_listener_init() < 0) {
        puts("CoAP listener initialization failed");
        return 1;
    }

    gyro_sampler_init();
    if (led_init() < 0) {
        puts("LED control unavailable; CoAP LED requests will fail");
    }

    if (coap_gw_init() < 0) {
        return 1;
    }

    event_loop(&_queue);
    return 0;
}