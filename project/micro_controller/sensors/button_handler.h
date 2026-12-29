#pragma once

#include "event.h"

/* Button handler: debounces the board button and tells short presses from long
 * presses. A short press sends a CoAP button notification, a long press starts
 * the gyro sampler until the button is released. */

/* Set up the button interrupt. The handler runs its events on the given queue,
 * which must already be initialized. Returns 0, or -1 on error. */
int button_handler_init(event_queue_t *queue);
