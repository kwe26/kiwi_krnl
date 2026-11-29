#!/usr/bin/env python3
"""Simple HTTP file server for tmphost/ used by Kiwi Network Explorer during `make run`."""
import http.server
import json
import os
import sys
import urllib.parse

ROOT = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "tmphost")
PORT = int(sys.argv[2] if len(sys.argv) > 2 else "8000")

os.makedirs(ROOT, exist_ok=True)
readme = os.path.join(ROOT, "README.txt")
if not os.listdir(ROOT):
    with open(readme, "w") as f:
        f.write("Drop files in tmphost/ on the host to browse and copy them into Kiwi via KiNet.\n")

class Handler(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=ROOT, **kwargs)
    def log_message(self, fmt, *args):
        pass
    def do_GET(self):
        parsed = urllib.parse.urlparse(self.path)
        if parsed.path == "/" and "json=1" in parsed.query:
            items = []
            for name in sorted(os.listdir(ROOT)):
                full = os.path.join(ROOT, name)
                if os.path.isfile(full):
                    items.append({"name": name, "size": os.path.getsize(full)})
            body = json.dumps({"dir": ROOT, "files": items}).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        super().do_GET()

if __name__ == "__main__":
    srv = http.server.ThreadingHTTPServer(("127.0.0.1", PORT), Handler)
    srv.serve_forever()
