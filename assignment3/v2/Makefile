# Eigenständige RIOT-Anwendung für die Aufgaben 3a bis 3d.
APPLICATION = iot_coap_v2
BOARD ?= native
RIOTBASE ?= $(CURDIR)/../../../RIOT

# GNRC stellt IPv6/UDP bereit; gcoap und shell implementieren CoAP und Terminal.
USEMODULE += netdev_default
USEMODULE += auto_init_gnrc_netif
USEMODULE += gnrc_ipv6_default
USEMODULE += gcoap
USEMODULE += shell
USEMODULE += shell_cmds_default
USEMODULE += saul_default
USEMODULE += cord_ep_standalone

CFLAGS+="-DSTDIO_RX_BUFSIZE=256"

include $(RIOTBASE)/Makefile.include
