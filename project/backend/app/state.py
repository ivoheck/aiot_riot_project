"""Shared CoAP device status and event state for the backend."""

import asyncio
import ipaddress
from datetime import datetime, timedelta, timezone
from typing import Optional

# One queue per connected webpage, filled by the CoAP part.
_listeners: set[asyncio.Queue] = set()
_node_hostinfo: Optional[str] = None
_node_ip: Optional[str] = None
_node_last_seen: Optional[datetime] = None
DEVICE_ONLINE_WINDOW = timedelta(seconds=30)


def _source_ip(hostinfo: str) -> str:
    if hostinfo.startswith("[") and "]" in hostinfo:
        address = hostinfo[1:hostinfo.index("]")]
    elif hostinfo.count(":") == 1:
        address, port = hostinfo.rsplit(":", 1)
        if not port.isdigit():
            address = hostinfo
    else:
        address = hostinfo

    try:
        return ipaddress.ip_address(address).compressed
    except ValueError:
        return address


def on_node_request(hostinfo: str) -> None:
    """Record the single controller's address and last-seen time."""
    global _node_hostinfo, _node_ip, _node_last_seen
    ip = _source_ip(hostinfo)
    was_online = (
        _node_last_seen is not None
        and datetime.now(timezone.utc) - _node_last_seen <= DEVICE_ONLINE_WINDOW
    )
    device_changed = ip != _node_ip or not was_online
    _node_hostinfo = hostinfo
    _node_ip = ip
    _node_last_seen = datetime.now(timezone.utc)
    if device_changed:
        _publish("device", connected_device())


def node_hostinfo() -> Optional[str]:
    return _node_hostinfo


def connected_device() -> dict:
    """Return the single controller with its recent-activity status."""
    now = datetime.now(timezone.utc)
    online = (
        _node_last_seen is not None
        and now - _node_last_seen <= DEVICE_ONLINE_WINDOW
    )
    return {
        "ip": _node_ip or "IP unbekannt",
        "online": online,
        "last_seen": _node_last_seen.isoformat() if _node_last_seen else None,
    }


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
