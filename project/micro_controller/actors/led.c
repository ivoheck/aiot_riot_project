#include <stdio.h>

#include "saul.h"
#include "saul_reg.h"

#include "led.h"

static saul_reg_t *_rgb_led;

int led_init(void)
{
    for (saul_reg_t *reg = saul_reg; reg != NULL; reg = reg->next) {
        if (reg->driver != NULL && reg->driver->type == SAUL_ACT_LED_RGB) {
            _rgb_led = reg;
            return 0;
        }
    }

    puts("led: no SAUL RGB actuator found");
    return -1;
}

int led_set_rgb(uint8_t red, uint8_t green, uint8_t blue)
{
    if (_rgb_led == NULL) {
        return -1;
    }

    phydat_t color = {
        .val = { red, green, blue },
        .unit = UNIT_NONE,
        .scale = 0
    };
    return (saul_reg_write(_rgb_led, &color) == 3) ? 0 : -1;
}