"""Shared state between the CoAP part and the web part.

Holds no data, only hands each event on to whoever wants to be notified.
"""

import asyncio
from typing import Optional

# One queue per connected webpage, filled by the CoAP part, drained by the web
# part. Items are (event name, data) tuples.
_listeners: set[asyncio.Queue] = set()
_node_hostinfo: Optional[str] = None


def on_node_request(hostinfo: str) -> None:
    """Remember the node address so the HTTP API can proxy LED commands."""
    global _node_hostinfo
    _node_hostinfo = hostinfo


def node_hostinfo() -> Optional[str]:
    return _node_hostinfo


def _publish(event: str, data) -> None:
    for queue in _listeners:
        queue.put_nowait((event, data))


def on_button_press(source: str) -> None:
    """Report a button press. Called by the CoAP part."""
    print(f"button press from {source}")
    _publish("press", {"source": source})


def on_gyro_sample(seq: int, x: int, y: int, z: int) -> None:
    """Report one gyro sample. Called by the CoAP part."""
    _publish("gyro", {"seq": seq, "x": x, "y": y, "z": z})


def subscribe() -> asyncio.Queue:
    """Register a listener; it receives every future event as (name, data)."""
    queue: asyncio.Queue = asyncio.Queue()
    _listeners.add(queue)
    return queue


def unsubscribe(queue: asyncio.Queue) -> None:
    _listeners.discard(queue)
