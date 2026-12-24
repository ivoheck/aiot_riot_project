"""Minimal CoAP test server: answers POST /btn, which the microcontroller sends."""

import asyncio

import aiocoap
import aiocoap.resource as resource


class ButtonResource(resource.Resource):
    async def render_post(self, request):
        print(f"POST /btn from {request.remote}")
        return aiocoap.Message(code=aiocoap.CHANGED)


async def main():
    root = resource.Site()
    root.add_resource(["btn"], ButtonResource())

    protocol = await aiocoap.Context.create_server_context(root)
    print("CoAP server listening on [::]:5683, resource: /btn")
    await asyncio.get_running_loop().create_future()


if __name__ == "__main__":
    asyncio.run(main())
