"""HTTP API and PDF presenter UI, alongside the CoAP device server."""

import asyncio
import json
from contextlib import asynccontextmanager
from pathlib import Path
import tempfile
import uuid
from urllib.parse import unquote

import aiocoap
from fastapi import FastAPI, HTTPException, Request
from fastapi.responses import FileResponse, StreamingResponse
from fastapi.staticfiles import StaticFiles

from . import coap, state

SSE_KEEPALIVE_S = 15
MAX_PDF_SIZE = 50 * 1024 * 1024
INDEX = Path(__file__).parent.parent / "static" / "index.html"


@asynccontextmanager
async def _lifespan(app: FastAPI):
    # The CoAP server runs in this process; it reports presses via state.py.
    server_context = await coap.start_coap_server()
    client_context = await aiocoap.Context.create_client_context()
    with tempfile.TemporaryDirectory(prefix="micro-presenter-") as upload_dir:
        app.state.coap_client = client_context
        app.state.pdf_directory = Path(upload_dir)
        app.state.pdfs = {}
        try:
            yield
        finally:
            await client_context.shutdown()
            await server_context.shutdown()


app = FastAPI(lifespan=_lifespan)
app.mount("/static", StaticFiles(directory=INDEX.parent), name="static")


@app.get("/")
async def index():
    return FileResponse(INDEX, media_type="text/html")


@app.get("/api/device")
async def get_device():
    return state.connected_device()


@app.post("/api/pdfs")
async def upload_pdf(request: Request):
    content_type = request.headers.get("content-type", "").split(";", 1)[0].strip()
    if content_type != "application/pdf":
        raise HTTPException(status_code=415, detail="Upload must be a PDF file")

    content_length = request.headers.get("content-length")
    if content_length is not None:
        try:
            if int(content_length) > MAX_PDF_SIZE:
                raise HTTPException(status_code=413, detail="PDF exceeds 50 MiB")
        except ValueError as exc:
            raise HTTPException(status_code=400, detail="Invalid Content-Length") from exc

    pdf_id = uuid.uuid4().hex
    temporary_path = request.app.state.pdf_directory / f"{pdf_id}.upload"
    pdf_path = request.app.state.pdf_directory / f"{pdf_id}.pdf"
    size = 0
    header = bytearray()

    try:
        with temporary_path.open("xb") as destination:
            async for chunk in request.stream():
                size += len(chunk)
                if size > MAX_PDF_SIZE:
                    raise HTTPException(status_code=413, detail="PDF exceeds 50 MiB")
                if len(header) < 5:
                    header.extend(chunk[:5 - len(header)])
                destination.write(chunk)

        if not header.startswith(b"%PDF-"):
            raise HTTPException(status_code=415, detail="File is not a valid PDF")

        temporary_path.replace(pdf_path)
    finally:
        if temporary_path.exists():
            temporary_path.unlink()

    filename = unquote(request.headers.get("x-filename", "presentation.pdf"))
    filename = filename.replace("\\", "/").rsplit("/", 1)[-1].strip()
    if not filename:
        filename = "presentation.pdf"
    request.app.state.pdfs[pdf_id] = {"path": pdf_path, "filename": filename}
    return {"id": pdf_id, "filename": filename}


@app.get("/api/pdfs/{pdf_id}")
async def get_pdf(pdf_id: str, request: Request):
    pdf = request.app.state.pdfs.get(pdf_id)
    if pdf is None:
        raise HTTPException(status_code=404, detail="PDF not found")
    return FileResponse(
        pdf["path"],
        media_type="application/pdf",
        headers={"Content-Disposition": "inline", "Cache-Control": "no-store"},
    )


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
            yield f"event: device\ndata: {json.dumps(state.connected_device())}\n\n"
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
