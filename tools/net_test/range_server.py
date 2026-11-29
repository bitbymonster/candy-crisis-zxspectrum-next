#!/usr/bin/env python3
# MIT licence (tools/net_test/LICENSE).
"""A plain-HTTP server for tools/net_test: one file, with Range (206) as GitHub Pages, itch.io's CDN
and S3 give it.  Loopback is refused by JNext's ESP, so give the machine's LAN address.
Usage: range_server.py FILE [PORT] [--slow]   (serves FILE as /<its name> on 0.0.0.0:PORT, 8080)"""
import os
import re
import sys
from http.server import BaseHTTPRequestHandler, HTTPServer

path = sys.argv[1]
port = int(sys.argv[2]) if len(sys.argv) > 2 and sys.argv[2].isdigit() else 8080
data = open(path, "rb").read()
name = "/" + os.path.basename(path)


class H(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def do_GET(self):
        if self.path != name:
            self.send_error(404)
            return
        m = re.match(r"bytes=(\d+)-(\d*)", self.headers.get("Range", ""))
        if not m:
            self.send_response(200)
            lo, hi = 0, len(data) - 1
        else:
            lo = int(m.group(1))
            hi = min(int(m.group(2)) if m.group(2) else len(data) - 1, len(data) - 1)
            self.send_response(206)
            self.send_header("Content-Range", f"bytes {lo}-{hi}/{len(data)}")
        self.send_header("Content-Type", "application/octet-stream")
        self.send_header("Content-Length", str(hi - lo + 1))
        self.send_header("Accept-Ranges", "bytes")
        self.send_header("Connection", "close")
        self.end_headers()
        # (a client that stops reading, as a downloader that gives up does: say so, not a traceback)
        body = memoryview(data)[lo:hi + 1]
        sent = 0
        try:
            while sent < len(body):
                sent += self.connection.send(body[sent:sent + 65536])
        except (BrokenPipeError, ConnectionResetError):
            sys.stderr.write("%s client closed after %d of %d bytes of the body\n" % (self.address_string(), sent, len(body)))
        self.close_connection = True

    def log_message(self, fmt, *args):
        sys.stderr.write("%s %s\n" % (self.address_string(), fmt % args))


HTTPServer(("0.0.0.0", port), H).serve_forever()
