"""CoAP part: receives POST /btn and POST /gyro from the microcontroller."""

import struct

import aiocoap
import aiocoap.resource as resource

from . import state

# sequence number, x, y, z as little-endian signed 16-bit values
GYRO_SAMPLE = struct.Struct("<Hhhh")


class ButtonResource(resource.Resource):
    async def render_post(self, request):
        state.on_button_press(request.remote.hostinfo)
        return aiocoap.Message(code=aiocoap.CHANGED)


class GyroResource(resource.Resource):
    async def render_post(self, request):
        if len(request.payload) == GYRO_SAMPLE.size:
            seq, x, y, z = GYRO_SAMPLE.unpack(request.payload)
            state.on_gyro_sample(seq, x, y, z)
        return aiocoap.Message(code=aiocoap.CHANGED)


async def start_coap_server() -> aiocoap.Context:
    """Start listening on the CoAP port. Call from a running event loop."""
    root = resource.Site()
    root.add_resource(["btn"], ButtonResource())
    root.add_resource(["gyro"], GyroResource())
    context = await aiocoap.Context.create_server_context(root)
    print(f"CoAP server listening on [::]:{aiocoap.COAP_PORT}, resources: /btn /gyro")
    return context
