"""Web part: a page that flashes green on every button press and shows the
gyro values as they arrive.

The page keeps one connection open (Server-Sent Events); each CoAP POST /btn
and /gyro is pushed through it immediately, so no polling is needed.
"""

import asyncio
import json
from contextlib import asynccontextmanager
from pathlib import Path

import aiocoap
from fastapi import FastAPI, HTTPException, Request
from fastapi.responses import FileResponse, StreamingResponse
from fastapi.staticfiles import StaticFiles

from . import coap, state

SSE_KEEPALIVE_S = 15
INDEX = Path(__file__).parent.parent / "static" / "index.html"


@asynccontextmanager
async def _lifespan(app: FastAPI):
    # The CoAP server runs in this process; it reports presses via state.py.
    server_context = await coap.start_coap_server()
    app.state.coap_client = await aiocoap.Context.create_client_context()
    yield
    await app.state.coap_client.shutdown()
    await server_context.shutdown()


app = FastAPI(lifespan=_lifespan)
app.mount("/static", StaticFiles(directory=INDEX.parent), name="static")


@app.get("/")
async def index():
    return FileResponse(INDEX, media_type="text/html")


async def _set_led(request: Request, path: str, payload: bytes = b""):
    try:
        await coap.set_led(request.app.state.coap_client, path, payload)
    except LookupError as exc:
        raise HTTPException(status_code=503, detail=str(exc)) from exc
    except (RuntimeError, aiocoap.error.Error, asyncio.TimeoutError, OSError) as exc:
        raise HTTPException(
            status_code=502, detail=f"Could not reach the LED node: {exc}"
        ) from exc


@app.put("/api/led")
async def set_rgb_led(request: Request):
    payload = await request.body()
    await _set_led(request, "led", payload)
    return {"ok": True}


@app.put("/api/led{color}")
async def set_named_led(color: str, request: Request):
    paths = {"red": "ledred", "green": "ledgreen", "blue": "ledblue"}
    if color not in paths:
        raise HTTPException(status_code=404, detail="Unknown LED color")
    await _set_led(request, paths[color])
    return {"ok": True}


@app.get("/events")
async def events():
    queue = state.subscribe()

    async def stream():
        try:
            while True:
                try:
                    item = await asyncio.wait_for(queue.get(), SSE_KEEPALIVE_S)
                except asyncio.TimeoutError:
                    yield ": keepalive\n\n"
                    continue
                event, data = item
                yield f"event: {event}\ndata: {json.dumps(data)}\n\n"
        finally:
            state.unsubscribe(queue)

    return StreamingResponse(stream(), media_type="text/event-stream")
