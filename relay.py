"""Read or set the blind relay over the local network."""

import argparse
import http.client
import json
import os
import re
import sys
import time
from urllib.parse import urlsplit


def request_relay(address, state=None, *, key=None, timeout=5):
    """Return {'on': bool, 'gpio': 25, 'level': 0 or 1} after a GET or explicit set."""
    url = urlsplit(address if "://" in address else f"http://{address}")
    if (
        url.scheme != "http"
        or not url.hostname
        or url.username is not None
        or url.path not in ("", "/")
        or url.query
        or url.fragment
    ):
        raise ValueError("use the ESP32 IPv4 address or hostname, optionally with a port")

    method, body, headers = "GET", None, {}
    if state is not None:
        if type(state) is not bool:
            raise ValueError("state must be True, False, or None")
        if key is None:
            key = os.environ.get("BLIND_RELAY_KEY", "")
        if not re.fullmatch(r"[0-9a-fA-F]{32,64}", key):
            raise ValueError("set BLIND_RELAY_KEY to the configured relay access key")
        method = "POST"
        body = b"1" if state else b"0"
        headers = {"X-Relay-Key": key, "Content-Type": "text/plain"}

    connection = http.client.HTTPConnection(url.hostname, url.port, timeout=timeout)
    try:
        connection.request(method, "/api/relay", body, headers)
        with connection.getresponse() as response:
            payload = response.read(1025)
            if response.status != 200:
                raise ValueError(f"HTTP {response.status}: {payload[:200].decode(errors='replace')!r}")
            if len(payload) > 1024:
                raise ValueError("oversized relay response")
    finally:
        connection.close()

    result = json.loads(payload)
    if (
        not isinstance(result, dict)
        or type(result.get("on")) is not bool
        or result.get("gpio") != 25
        or type(result.get("level")) is not int
        or result["level"] not in (0, 1)
    ):
        raise ValueError("unexpected relay status response")
    if state is not None and result["on"] != state:
        raise ValueError("ESP32 did not confirm the requested relay state")
    return result


def run_power_sequence(address):
    """If initially off, turn on for 20s before the off 2s, on 7s, off 2s, on sequence."""
    initial = request_relay(address)
    if not initial["on"]:
        request_relay(address, True)
        print("Relay on confirmed. Waiting 20 seconds.")
        time.sleep(20)
    else:
        print("Relay is already on. Skipping the initial 20-second wait.")

    steps = ((False, 2), (True, 7), (False, 2), (True, None))
    for state, duration in steps:
        request_relay(address, state)
        print(f"Relay {'on' if state else 'off'} confirmed.")
        if duration is not None:
            time.sleep(duration)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("address", help="ESP32 IP address or hostname")
    parser.add_argument(
        "action",
        choices=("status", "on", "off", "1", "0", "power-sequence"),
    )
    args = parser.parse_args()
    state = None if args.action == "status" else args.action in ("on", "1")
    try:
        if args.action == "power-sequence":
            run_power_sequence(args.address)
        else:
            print(json.dumps(request_relay(args.address, state)))
    except (OSError, ValueError, http.client.HTTPException) as error:
        print(f"Relay state unconfirmed. {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
