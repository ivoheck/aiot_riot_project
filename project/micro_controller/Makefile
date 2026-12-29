APPLICATION = micro_controller
BOARD ?= adafruit-feather-nrf52840-sense
RIOTBASE ?= $(CURDIR)/../../../RIOT

FEATURES_REQUIRED += periph_gpio_irq
USEMODULE += event
USEMODULE += ztimer_msec

# IPv6 over the radio link and CoAP for the gateway.
USEMODULE += netdev_default
USEMODULE += auto_init_gnrc_netif
USEMODULE += gnrc_ipv6_default
USEMODULE += gcoap
USEMODULE += saul_default

# Gyro sensor on the board (initialized in sensors/gyro_sampler.c).
USEMODULE += lsm6dsxx

SRC = main.c
SRC += gateways/coap_gateway.c
SRC += actors/led.c
SRC += sensors/gyro_sampler.c
SRC += sensors/button_handler.c
SRC += coap/coap_listener.c

# Target as "[IPv6%Interface]:Port", override on the make command line.
REMOTE_ENDPOINT ?= ""
CFLAGS += -DREMOTE_ENDPOINT='"$(REMOTE_ENDPOINT)"'

DEVELHELP ?= 1
include $(RIOTBASE)/Makefile.include