# Project

Sends an empty CoAP `POST /btn` from the microcontroller to a laptop when the
button is pressed briefly. A long press only prints to the serial terminal.

- `micro_controller/`: RIOT firmware (Adafruit Feather nRF52840 Sense)
- `backend/coap_server.py`: CoAP test server for the laptop
- `run_project.sh`: build, flash and open the node's terminal
- `setup_pi.sh`: border router setup for the Pi

All commands below are run from this folder (`project/`).

## 1. Remote address (`Makefile.local`)

The target is read from `project/micro_controller/Makefile.local`. The file is
git-ignored and read automatically by RIOT, create it yourself:

```make
REMOTE_ENDPOINT = [<laptop IPv6>%<interface>]:5683
```

Without quotes. Example with the laptop's private WLAN address:

```make
REMOTE_ENDPOINT = [fd7f:82af:e52e:0:292c:f01d:b581:3475]:5683
```

## 2. Raspberry Pi (6LoWPAN border router)

Requirements on the Pi: `iwpan`, and `tcpdump` for debugging.

The node's global address, link-local address and MAC address live in
`setup_pi.local.sh` next to `setup_pi.sh`. It is git-ignored: copy
`setup_pi.local.sh.example` and fill in your node's values from `ifconfig`
on its serial terminal. The link-local address has to be copied, it cannot
be derived from the MAC on this board. Without the file the script stops
with a message. Everything else is set up by
the script: radio on channel 15, PAN `0x23` (RIOT defaults), packet
forwarding, a route for the node's prefix into the radio, and fixed neighbor
entries for the node (neighbor discovery fails for its global address).

```sh
sudo bash setup_pi.sh
```

All of this is lost on reboot, so run the script again after one. If the
node's prefix changes, update `NODE_ADDR` in `setup_pi.local.sh` and the
laptop route in step 3.

## 3. Laptop

The CoAP server needs Python 3 with `aiocoap`:

```sh
python3 -m venv ~/coap-venv
~/coap-venv/bin/pip install aiocoap
~/coap-venv/bin/python -u backend/coap_server.py
```

It prints `POST /btn from ...` for every message and answers `2.04 Changed`.

The laptop must send replies to the node through the Pi and from the address
the node wrote to, otherwise gcoap on the node discards them. This route is
also lost on reboot:

```sh
sudo ip -6 route replace 2001:67c:254:b0b2::/64 via fe80::6b0f:ea7a:a7ea:ade8 dev wlo1 src fd7f:82af:e52e:0:292c:f01d:b581:3475
```

`fe80::6b0f:...` is the Pi's link-local address (`ip -6 addr` on the Pi),
`src` is the laptop address used in `Makefile.local`.

## 4. Build and flash

```sh
bash run_project.sh
```

`run_project.sh` needs the ARM toolchain (`arm-none-eabi-gcc`).

Wait about ten seconds after boot, then press the button briefly. Expected on
the node: `CALL: short_press` and `coap_gw: response 2.04`.
