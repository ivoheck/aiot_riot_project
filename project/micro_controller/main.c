#include <stdio.h>

#include "event.h"
#include "actors/led.h"
#include "gateways/coap_gateway.h"
#include "coap/coap_listener.h"
#include "sensors/button_handler.h"
#include "sensors/gyro_sampler.h"

static event_queue_t _queue;

int main(void)
{
    event_queue_init(&_queue);

    if (button_handler_init(&_queue) < 0) {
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
