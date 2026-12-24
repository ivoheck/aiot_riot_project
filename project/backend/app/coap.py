"""CoAP part: receives POST /btn from the microcontroller."""

import aiocoap
import aiocoap.resource as resource

from . import state


class ButtonResource(resource.Resource):
    async def render_post(self, request):
        state.on_button_press(request.remote.hostinfo)
        return aiocoap.Message(code=aiocoap.CHANGED)


async def start_coap_server() -> aiocoap.Context:
    """Start listening on the CoAP port. Call from a running event loop."""
    root = resource.Site()
    root.add_resource(["btn"], ButtonResource())
    context = await aiocoap.Context.create_server_context(root)
    print(f"CoAP server listening on [::]:{aiocoap.COAP_PORT}, resource: /btn")
    return context
