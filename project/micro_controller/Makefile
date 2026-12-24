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

SRC = main.c
SRC += gateways/coap_gateway.c

# Target as "[IPv6%Interface]:Port", override on the make command line.
REMOTE_ENDPOINT ?= ""
CFLAGS += -DREMOTE_ENDPOINT='"$(REMOTE_ENDPOINT)"'

DEVELHELP ?= 1
include $(RIOTBASE)/Makefile.include