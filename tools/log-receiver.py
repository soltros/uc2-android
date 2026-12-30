#!/usr/bin/env python3
"""Receives log uploads from the Android port: POST /upload?name=<file> -> raw body."""
import os
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

OUT = os.environ.get("UC2_LOG_DIR", "incoming")
MAX = 32 * 1024 * 1024


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        self.send_response(200)
        self.end_headers()
        self.wfile.write(b"ok\n")

    def do_POST(self):
        q = parse_qs(urlparse(self.path).query)
        name = os.path.basename(q.get("name", ["upload.bin"])[0]) or "upload.bin"
        name = "".join(c for c in name if c.isalnum() or c in "._-")
        n = int(self.headers.get("Content-Length", "0"))
        if n < 0 or n > MAX:
            self.send_response(413)
            self.end_headers()
            return
        data = self.rfile.read(n)
        os.makedirs(OUT, exist_ok=True)
        stamp = time.strftime("%Y%m%d-%H%M%S")
        for path in (os.path.join(OUT, f"{stamp}-{name}"), os.path.join(OUT, f"latest-{name}")):
            with open(path, "wb") as f:
                f.write(data)
        print(f"{time.strftime('%H:%M:%S')} got {name} ({n} bytes)", flush=True)
        self.send_response(200)
        self.end_headers()
        self.wfile.write(b"ok\n")


if __name__ == "__main__":
    print(f"listening on 0.0.0.0:8787 -> {OUT}", flush=True)
    ThreadingHTTPServer(("0.0.0.0", 8787), Handler).serve_forever()
