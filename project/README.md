# Project

The node (RIOT, Adafruit Feather nRF52840 Sense) reports button and gyro events
to the backend over CoAP. The backend also hosts MICRO.Presenter, a browser-based
PDF presentation tool with the status of the connected controller.

```
project/
├── micro_controller/   node firmware
├── backend/            CoAP server + FastAPI, one process
├── run_project.sh      build and flash the node
├── setup_pi.sh         Pi border router setup
└── README.md
```

Run all commands from this folder.

## 1. Pi (border router)

Needs `iwpan`. Fill in your node's global address, link-local address and MAC
(see `ifconfig` on the node's terminal) in `setup_pi.local.sh`. It is
git-ignored, copy `setup_pi.local.sh.example`. The link-local address cannot
be derived from the MAC on this board.

```sh
sudo bash setup_pi.sh
```

This sets channel 15, PAN `0x23` (RIOT defaults), packet forwarding, a route
for the node's prefix into the radio, and fixed neighbor entries for the node.
It is lost on reboot, run it again after one.

## 2. Remote device (backend)

Needs Python 3 with `fastapi`, `uvicorn`, `aiocoap`:

```sh
python3 -m venv ~/coap-venv
~/coap-venv/bin/pip install fastapi uvicorn aiocoap
bash backend/start_server.sh
```

CoAP on UDP 5683, HTTP on TCP 8000. Open `http://localhost:8000/` to use
MICRO.Presenter. Select a PDF (up to 50 MiB) to upload it to the backend and
present it with the page and zoom controls. Button and gyro events continue to
arrive immediately over Server-Sent Events while the PDF viewer is open. PDF.js
is loaded from jsDelivr, so the browser needs an Internet connection. Uploaded
PDFs are temporary and are removed when the backend stops.

The device panel shows the single MicroController IP observed by the backend.
It is shown as online when a CoAP message was received during the last
30 seconds; otherwise it is shown as offline. Until the first CoAP message,
the IP is shown as unknown.

The node accepts `PUT /ledred`, `PUT /ledgreen` and `PUT /ledblue` without a
payload. `PUT /led` accepts three decimal RGB values from 0 to 255, for example
`coap put <node-address>:5683 /led 255 80 0`. The script uses `~/coap-venv`,
set `VENV=...` for another environment.

Replies to the node must go through the Pi and use the address the node sent
to, otherwise gcoap on the node discards them. This route is lost on reboot:

```sh
sudo ip -6 route replace <node prefix>/64 via <pi link-local> dev <interface> src <laptop address from Makefile.local>
```

## 3. Node

The target is read from `micro_controller/Makefile.local`. It is git-ignored,
create it with the laptop's address, without quotes:

```make
REMOTE_ENDPOINT = [<laptop IPv6>]:5683
```

Build, flash and open the terminal (needs `arm-none-eabi-gcc`):

```sh
bash run_project.sh
```

Wait a few seconds after boot, then press the button briefly. Expected on
the node: `CALL: short_press` and `coap_gw: response 2.04`.
