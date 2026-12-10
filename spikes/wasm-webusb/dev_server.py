"""Development server for the Sniffy WebAssembly build.

* Serves the build directory (no-store, so a rebuild is never masked by the browser cache).
* Proxies /scripts/* to https://sniffylab.com/scripts/* so the app can reach the login and firmware
  scripts same-origin. The production scripts send no CORS headers; in production, host the web app
  on sniffylab.com itself and no proxy is needed.

Single-threaded Wasm needs no COOP/COEP headers. http://127.0.0.1 counts as a secure context, which
Web Serial and WebUSB require.

    python dev_server.py <build-dir> [port]
"""
import http.client
import http.server
import os
import sys
from pathlib import Path

UPSTREAM_HOST = "sniffylab.com"
PROXY_PREFIX = "/scripts/"
# Optional: your browser's WordPress cookie ("wordpress_logged_in_...=...; ..."), copied from the
# developer tools of a logged-in sniffylab.com tab. The proxy sends it upstream, which makes the
# session-based sign-in of the web app work from localhost. Never commit it.
WP_COOKIE = os.environ.get("SNIFFY_WP_COOKIE", "")
SKIP_RESPONSE_HEADERS = {"transfer-encoding", "connection", "content-encoding", "content-length",
                         "keep-alive", "set-cookie", "report-to", "nel", "alt-svc", "date", "server"}


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map, ".wasm": "application/wasm"}

    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def _proxy(self):
        length = int(self.headers.get("Content-Length") or 0)
        body = self.rfile.read(length) if length else None
        headers = {"User-Agent": "sniffy-web-dev-proxy"}
        if self.headers.get("Content-Type"):
            headers["Content-Type"] = self.headers["Content-Type"]
        if WP_COOKIE:
            headers["Cookie"] = WP_COOKIE
        connection = http.client.HTTPSConnection(UPSTREAM_HOST, timeout=30)
        try:
            connection.request(self.command, self.path, body=body, headers=headers)
            response = connection.getresponse()
            payload = response.read()  # redirects are passed through, never followed
        except OSError as error:
            self.send_error(502, f"upstream request failed: {error}")
            return
        finally:
            connection.close()
        self.send_response(response.status)
        for name, value in response.getheaders():
            if name.lower() not in SKIP_RESPONSE_HEADERS:
                self.send_header(name, value)
        self.send_header("Content-Length", str(len(payload)))
        self.end_headers()
        self.wfile.write(payload)

    def do_GET(self):
        if self.path.startswith(PROXY_PREFIX):
            self._proxy()
        else:
            super().do_GET()

    def do_POST(self):
        if self.path.startswith(PROXY_PREFIX):
            self._proxy()
        else:
            self.send_error(405)


def main():
    root = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path.cwd()
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 8090
    handler = lambda *args, **kwargs: Handler(*args, directory=str(root), **kwargs)
    server = http.server.ThreadingHTTPServer(("127.0.0.1", port), handler)
    print(f"Serving {root} on http://127.0.0.1:{port}/sniffy.html (proxying {PROXY_PREFIX} to {UPSTREAM_HOST})")
    server.serve_forever()


if __name__ == "__main__":
    main()
