"""Shared state between the CoAP part and the web part."""

from datetime import datetime

# Most recent button press: {"source": ..., "time": ...}, or None so far.
_last_press = None


def on_button_press(source: str) -> None:
    """Record a button press. Called by the CoAP part, read by the web part."""
    global _last_press
    _last_press = {
        "source": source,
        "time": datetime.now().isoformat(timespec="milliseconds"),
    }
    print(f"button press at {_last_press['time']} from {source}")


def get_last_press() -> dict | None:
    return _last_press
