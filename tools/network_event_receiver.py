#!/usr/bin/env python3
"""Small development-only HTTP receiver for RT-Spark event posts."""

from __future__ import annotations

import argparse
import json
from http.server import BaseHTTPRequestHandler, HTTPServer
from typing import Any


MAX_BODY_BYTES = 256
_seen_sequences: set[int] = set()


class EventHandler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def do_POST(self) -> None:  # noqa: N802 - stdlib handler API
        if self.path != "/events":
            self._reply(404)
            return

        try:
            content_length = int(self.headers.get("Content-Length", "-1"))
        except ValueError:
            self._reply(400)
            return
        if content_length < 1 or content_length > MAX_BODY_BYTES:
            self._reply(413 if content_length > MAX_BODY_BYTES else 400)
            return

        try:
            raw_body = self.rfile.read(content_length)
            event: Any = json.loads(raw_body)
        except (OSError, json.JSONDecodeError):
            self._reply(400)
            return
        if not isinstance(event, dict) or not {
            "sequence", "timestamp_ticks", "type", "value"
        }.issubset(event):
            self._reply(400)
            return
        if any(type(event[key]) is not int for key in
               ("sequence", "timestamp_ticks", "type", "value")):
            self._reply(400)
            return

        sequence = event["sequence"]
        if sequence not in _seen_sequences:
            _seen_sequences.add(sequence)
            print(json.dumps(event, sort_keys=True), flush=True)
        self._reply(204)

    def _reply(self, status: int) -> None:
        self.send_response_only(status)
        self.send_header("Content-Length", "0")
        self.send_header("Connection", "close")
        self.end_headers()
        self.close_connection = True

    def log_message(self, format_string: str, *args: object) -> None:
        print(f"receiver: {format_string % args}", flush=True)


class ReusableHTTPServer(HTTPServer):
    allow_reuse_address = True


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bind", default="127.0.0.1",
                        help="listen address; use 0.0.0.0 on a trusted LAN")
    parser.add_argument("--port", type=int, default=8080)
    args = parser.parse_args()
    if not 1 <= args.port <= 65535:
        parser.error("--port must be between 1 and 65535")

    server = ReusableHTTPServer((args.bind, args.port), EventHandler)
    print(f"Development event receiver listening on {args.bind}:{args.port}/events",
          flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
