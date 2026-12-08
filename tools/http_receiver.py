#!/usr/bin/env python3
"""Test receiver for MeshCore HTTP channel forwarding.

Prints each POSTed channel message (and the Authorization header, if any).

  python3 tools/http_receiver.py                 # listen on 0.0.0.0:8080
  python3 tools/http_receiver.py --status 503    # reply with an error, to test retries
  python3 tools/http_receiver.py --delay 7       # reply slowly, to test timeouts

Point the device at it with:  set http.url http://<this computer's IP>:8080/meshcore
"""
import argparse
import json
import time
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer


def make_handler(status, delay):
    class Handler(BaseHTTPRequestHandler):
        def do_POST(self):
            length = int(self.headers.get("Content-Length") or 0)
            body = self.rfile.read(length)
            now = datetime.now().strftime("%H:%M:%S")
            print(f"--- {now}  POST {self.path}  from {self.client_address[0]}")
            auth = self.headers.get("Authorization")
            print(f"Authorization: {auth if auth is not None else '(none)'}")
            try:
                msg = json.loads(body)
                print(json.dumps(msg, indent=2, ensure_ascii=False))
            except ValueError:
                print(f"(not JSON) {body!r}")

            if delay:
                time.sleep(delay)
            self.send_response(status)
            self.send_header("Content-Type", "application/json")
            self.end_headers()
            self.wfile.write(b'{"ok":true}' if 200 <= status < 300 else b'{"ok":false}')
            print(f"replied {status}", flush=True)

        def log_message(self, *args):   # quiet the default per-request log line
            pass

    return Handler


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--host", default="0.0.0.0")
    p.add_argument("--port", type=int, default=8080)
    p.add_argument("--status", type=int, default=200, help="HTTP status to reply with (default 200)")
    p.add_argument("--delay", type=float, default=0, help="seconds to wait before replying")
    args = p.parse_args()

    server = ThreadingHTTPServer((args.host, args.port), make_handler(args.status, args.delay))
    print(f"Listening on {args.host}:{args.port} (status {args.status}, delay {args.delay}s). Ctrl+C to stop.",
          flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
