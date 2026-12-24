#!/bin/bash
# Starts the backend (CoAP server on UDP 5683, HTTP API on TCP 8000).
# Needs Python with fastapi, uvicorn and aiocoap.
#   VENV=~/other-venv bash start_server.sh   to use another virtual environment

cd "$(dirname "$(readlink -f "$0")")"

VENV="${VENV:-$HOME/coap-venv}"

if [ ! -x "$VENV/bin/python" ]; then
    echo "No virtual environment at $VENV" >&2
    echo "Create one with: python3 -m venv $VENV && $VENV/bin/pip install fastapi uvicorn aiocoap" >&2
    exit 1
fi

exec "$VENV/bin/python" -u main.py
