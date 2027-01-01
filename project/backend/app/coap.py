"""CoAP part: receives POST /btn and POST /gyro from the microcontroller."""

import struct

import socket
import aiocoap
import aiocoap.resource as resource

from . import state

# sequence number, x, y, z as little-endian signed 16-bit values
GYRO_SAMPLE = struct.Struct("<Hhhh")

def get_local_ipv6() -> str:
    try:
        # Baut eine virtuelle UDP-Verbindung zu einer öffentlichen IPv6-Adresse auf (Google DNS),
        # um die ausgehende lokale IPv6-Schnittstelle zu ermitteln. Es werden keine Pakete gesendet.
        with socket.socket(socket.AF_INET6, socket.SOCK_DGRAM) as s:
            s.connect(("2001:4860:4860::8888", 80))
            return s.getsockname()[0]
    except Exception:
        return "::1"  # Fallback auf Localhost, falls kein IPv6-Netzwerk verfügbar ist

class ButtonResource(resource.Resource):
    async def render_post(self, request):
        state.on_node_request(request.remote.hostinfo)
        state.on_button_press(request.remote.hostinfo)
        return aiocoap.Message(code=aiocoap.CHANGED)


class GyroResource(resource.Resource):
    async def render_post(self, request):
        state.on_node_request(request.remote.hostinfo)
        if len(request.payload) == GYRO_SAMPLE.size:
            seq, x, y, z = GYRO_SAMPLE.unpack(request.payload)
            state.on_gyro_sample(seq, x, y, z)
        response = aiocoap.Message(code=aiocoap.CHANGED)
        if request.mtype == aiocoap.NON:
            response.opt.no_response = 0x02
        return response


async def start_coap_server() -> aiocoap.Context:
    """Start listening on the CoAP port. Call from a running event loop."""
    root = resource.Site()
    root.add_resource(["btn"], ButtonResource())
    root.add_resource(["gyro"], GyroResource())
    context = await aiocoap.Context.create_server_context(root)
    ipv6_addr = get_local_ipv6()
    print(f"CoAP server listening on [{ipv6_addr}]:{aiocoap.COAP_PORT}, resources: /btn /gyro")
    return context


async def set_led(client: aiocoap.Context, path: str, payload: bytes = b""):
    """Send an LED update to the last node that contacted this server."""
    hostinfo = state.node_hostinfo()
    if hostinfo is None:
        raise LookupError("No node address is known yet; wait for a board event")

    # Incoming hostinfo may include the node's ephemeral source port. CoAP
    # requests to the node must instead use its server port, 5683.
    host = hostinfo.rsplit(":", 1)[0] if hostinfo.count(":") == 1 else hostinfo
    if host.startswith("[") and "]" in host:
        host = host[:host.index("]") + 1]
    uri = f"coap://{host}:5683/{path}"
    response = await client.request(
        aiocoap.Message(code=aiocoap.PUT, uri=uri, payload=payload)
    ).response
    if response.code != aiocoap.CHANGED:
        raise RuntimeError(f"Node rejected LED update: {response.code}")
