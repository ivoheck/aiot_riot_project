"""Web part: HTTP API of the backend."""

from contextlib import asynccontextmanager

from fastapi import FastAPI

from . import coap, state


@asynccontextmanager
async def _lifespan(app: FastAPI):
    # The CoAP server runs in this process; it reports presses via state.py.
    context = await coap.start_coap_server()
    yield
    await context.shutdown()


app = FastAPI(lifespan=_lifespan)


@app.get("/button/press")
async def last_press():
    """The most recent button press, or null if there was none."""
    return state.get_last_press()
