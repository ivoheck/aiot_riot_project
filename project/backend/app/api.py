"""Web part: a page that flashes green on every button press.

The page keeps one connection open (Server-Sent Events); each CoAP POST /btn
is pushed through it immediately, so no polling is needed.
"""

import asyncio
from contextlib import asynccontextmanager
from pathlib import Path

from fastapi import FastAPI
from fastapi.responses import FileResponse, StreamingResponse

from . import coap, state

SSE_KEEPALIVE_S = 15
INDEX = Path(__file__).parent.parent / "static" / "index.html"


@asynccontextmanager
async def _lifespan(app: FastAPI):
    # The CoAP server runs in this process; it reports presses via state.py.
    context = await coap.start_coap_server()
    yield
    await context.shutdown()


app = FastAPI(lifespan=_lifespan)


@app.get("/")
async def index():
    return FileResponse(INDEX, media_type="text/html")


@app.get("/events")
async def events():
    queue = state.subscribe()

    async def stream():
        try:
            while True:
                try:
                    source = await asyncio.wait_for(queue.get(), SSE_KEEPALIVE_S)
                except asyncio.TimeoutError:
                    yield ": keepalive\n\n"
                    continue
                yield f"data: {source}\n\n"
        finally:
            state.unsubscribe(queue)

    return StreamingResponse(stream(), media_type="text/event-stream")
