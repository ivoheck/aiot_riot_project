# /// script
# requires-python = ">=3.9"
# dependencies = [
#     "aiocoap>=0.4.7",
#     "fastapi>=0.128.8",
#     "uvicorn[standard]>=0.39.0",
# ]
# ///
"""Entry point: runs the web part, which also starts the CoAP part."""

import uvicorn

from app.api import app

HTTP_PORT = 8000

if __name__ == "__main__":
    uvicorn.run(app, host="::", port=HTTP_PORT)
