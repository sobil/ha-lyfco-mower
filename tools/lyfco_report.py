#!/usr/bin/env python3
"""Report a Lyfco mower over its local protocol without Home Assistant."""

from __future__ import annotations

import argparse
import asyncio
import importlib.util
from pathlib import Path
import socket
import sys
import types


COMPONENT_DIR = Path(__file__).resolve().parents[1] / "custom_components" / "lyfco_mower"


def load_protocol():
    package = types.ModuleType("lyfco_mower")
    package.__path__ = [str(COMPONENT_DIR)]
    sys.modules["lyfco_mower"] = package

    for name in ("const", "protocol"):
        spec = importlib.util.spec_from_file_location(
            f"lyfco_mower.{name}",
            COMPONENT_DIR / f"{name}.py",
        )
        if spec is None or spec.loader is None:
            raise RuntimeError(f"Could not load {name}.py")
        module = importlib.util.module_from_spec(spec)
        sys.modules[spec.name] = module
        spec.loader.exec_module(module)

    return sys.modules["lyfco_mower.protocol"]


def build_vsp(payload: str) -> bytes:
    raw = payload.encode("latin-1")
    total = len(raw) + 20
    frame = bytearray(total)
    frame[0:2] = b"0h"
    frame[2:4] = total.to_bytes(2, "big")
    frame[8] = 0x65
    frame[10:12] = (total - 8).to_bytes(2, "big")
    frame[15] = 1
    frame[20:] = raw
    for index in range(8, total):
        frame[index] ^= 0x30
    return bytes(frame)


def decode_vsp(datagram: bytes) -> str:
    if len(datagram) < 20 or datagram[0:2] != b"0h":
        return ""
    declared = int.from_bytes(datagram[2:4], "big")
    available = min(declared, len(datagram))
    decoded = bytearray(datagram[:available])
    for index in range(8, available):
        decoded[index] ^= decoded[0]
    return bytes(decoded[20:]).decode("latin-1", errors="replace")


def udp_search(host: str, port: int = 64536, timeout: float = 2.0):
    udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    udp.settimeout(timeout)
    udp.bind(("0.0.0.0", 0))
    local_port = udp.getsockname()[1]
    try:
        udp.sendto(build_vsp(f"CodeName=Search&port={local_port}"), (host, port))
        datagram, _address = udp.recvfrom(65535)
        message = decode_vsp(datagram)
    except (socket.timeout, OSError):
        return None
    finally:
        udp.close()

    if not message.startswith("CodeName=SearchAck"):
        return None
    fields = {}
    for item in message.split("&"):
        if "=" in item:
            key, value = item.split("=", 1)
            if key in {"DevName", "ByName", "Mac", "Mip"}:
                fields[key] = value
    device_name = fields.get("DevName", "")
    return {
        "model": fields.get("ByName") or device_name.split("_", 1)[0] or "unknown",
        "firmware": device_name or "unknown",
        "mac": fields.get("Mac", "unknown"),
        "mip": fields.get("Mip", "unknown"),
    }


async def report(host: str, port: int) -> int:
    discovered = udp_search(host)
    udp_confirmed = discovered is not None
    print(f"host: {host}:{port}")
    print(f"udp_discovery: {'yes' if udp_confirmed else 'no'}")
    if discovered:
        print(f"model: {discovered['model']}")
        print(f"firmware: {discovered['firmware']}")
        print(f"mac: {discovered['mac']}")

    protocol = load_protocol()
    client = protocol.LyfcoMowerClient(host, port)
    try:
        status = await client.async_get_status()
    except protocol.LyfcoError as error:
        print("tcp_status: no")
        print(f"error: {error}")
        return 0 if udp_confirmed else 1
    finally:
        await client.async_close()

    active_alarms = [
        protocol.ALARM_KEYS[index]
        for index, active in enumerate(status.alarm_flags)
        if active
    ]
    print("tcp_status: yes")
    print(f"model: {status.model or 'unknown'}")
    print(f"firmware: {status.firmware or 'unknown'}")
    print(f"voltage: {status.voltage:.2f} V")
    print(f"runtime_hours: {status.runtime_hours}")
    print(f"charge_hours: {status.charge_hours}")
    print(f"alarms: {', '.join(active_alarms) if active_alarms else 'none'}")
    return 0


def main() -> int:
    if sys.version_info < (3, 11):
        print("Python 3.11 or newer is required.", file=sys.stderr)
        return 1
    parser = argparse.ArgumentParser(
        description="Read a Lyfco mower over local UDP/TCP without Home Assistant."
    )
    parser.add_argument("host", nargs="?", default="192.168.1.176")
    parser.add_argument("--port", type=int, default=9600)
    args = parser.parse_args()
    return asyncio.run(report(args.host, args.port))


if __name__ == "__main__":
    raise SystemExit(main())
