#!/usr/bin/env python3
"""A stand-in for the Xbox Device Portal, to test tools/xbox/deploy.sh.
"""

import http.server, json, os, ssl
from datetime import datetime

LOG = []

class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *a):
        pass

    def _record(self, method, body=b""):
        LOG.append({
            "method": method,
            "path": self.path,
            "auth": self.headers.get("Authorization", ""),
            "csrf": self.headers.get("X-CSRF-Token", ""),
            "ctype": self.headers.get("Content-Type", ""),
            "bytes": len(body),
            "at": datetime.now().isoformat(timespec="seconds"),
        })

    def _send(self, code, payload):
        data = json.dumps(payload).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        self._record("GET")
        if self.path == "/api/auth/csrf-token":
            self._send(200, {"CSRF-Token": "mock-csrf-token"})
        elif self.path == "/__ping":
            self._send(200, {"ok": True})
        elif self.path == "/__requests":
            self._send(200, LOG)
        else:
            self._send(404, {"error": "not found"})

    def do_POST(self):
        length = int(self.headers.get("Content-Length", "0"))
        body = self.rfile.read(length)
        self._record("POST", body)
        if self.path in ("/api/app/packagemanager/certificate",
                         "/api/app/packagemanager/package"):
            if self.headers.get("X-CSRF-Token") != "mock-csrf-token":
                self._send(403, {"error": "CSRF"})
                return
            if b'name="file"' not in body:
                self._send(400, {"error": "no file field"})
                return
            self._send(200, {"accepted": True, "path": self.path})
        else:
            self._send(404, {"error": "not found"})

def main():
    port = int(os.environ.get("MOCK_PORT", "11443"))
    cert = os.environ.get("MOCK_CERT", "/tmp/mock-portal.pem")
    srv = http.server.ThreadingHTTPServer(("0.0.0.0", port), Handler)
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(cert)
    srv.socket = ctx.wrap_socket(srv.socket, server_side=True)
    print(f"mock portal on https://0.0.0.0:{port}", flush=True)
    srv.serve_forever()

if __name__ == "__main__":
    main()
