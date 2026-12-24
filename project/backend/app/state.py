"""Shared state between the CoAP part and the web part.

Holds no data, only hands each button press on to whoever wants to be notified.
"""

import asyncio

# One queue per connected webpage, filled by the CoAP part, drained by the web part.
_listeners: set[asyncio.Queue] = set()


def on_button_press(source: str) -> None:
    """Report a button press. Called by the CoAP part."""
    print(f"button press from {source}")
    for queue in _listeners:
        queue.put_nowait(source)


def subscribe() -> asyncio.Queue:
    """Register a listener; it receives the source of every future press."""
    queue: asyncio.Queue = asyncio.Queue()
    _listeners.add(queue)
    return queue


def unsubscribe(queue: asyncio.Queue) -> None:
    _listeners.discard(queue)
