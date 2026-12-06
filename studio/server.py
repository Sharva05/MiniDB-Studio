#!/usr/bin/env python3
"""Local-only HTTP bridge for the persistent C++ MiniDB worker. Standard library only."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import signal
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = Path(__file__).resolve().parent.parent
WEB = ROOT / "studio" / "web"
MAX_BODY = 65536
STATIC = {"/": ("index.html", "text/html; charset=utf-8"),
          "/app.js": ("app.js", "application/javascript; charset=utf-8"),
          "/style.css": ("style.css", "text/css; charset=utf-8")}


class Worker:
    def __init__(self, binary, database):
        self.lock = threading.Lock()
        self.process = subprocess.Popen([str(binary), "--studio", str(database)],
                                        stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        try:
            self.request("S")  # Validate startup and snapshot before opening HTTP port.
        except BaseException:
            self.close()
            raise

    def request(self, command):
        # Serialize operations; the C++ database has a single owner and no concurrency support.
        with self.lock:
            if self.process.poll() is not None:
                raise RuntimeError("Database worker stopped. Check the terminal and restart Studio.")
            try:
                self.process.stdin.write((command + "\n").encode("ascii"))
                self.process.stdin.flush()
                line = self.process.stdout.readline()
            except (BrokenPipeError, OSError) as exc:
                raise RuntimeError("Database worker stopped. Restart Studio.") from exc
            if not line:
                raise RuntimeError("Database worker stopped. Check the terminal and restart Studio.")
            return json.loads(line)

    def close(self):
        self.process.terminate()
        try:
            self.process.wait(timeout=3)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait()
        self.process.stdin.close()
        self.process.stdout.close()


class Handler(BaseHTTPRequestHandler):
    server_version = "MiniDBStudio/1.0"

    def send(self, status, body, content_type):
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("X-Frame-Options", "DENY")
        self.send_header("Content-Security-Policy", "default-src 'self'; object-src 'none'; base-uri 'none'; frame-ancestors 'none'; style-src 'self' 'unsafe-inline'")
        self.end_headers()
        self.wfile.write(body)

    def json(self, status, payload):
        self.send(status, json.dumps(payload, ensure_ascii=True).encode("utf-8"), "application/json")

    def local_request(self):
        port = self.server.server_address[1]
        hosts = {f"127.0.0.1:{port}", f"localhost:{port}"}
        host = self.headers.get("Host", "")
        origin = self.headers.get("Origin")
        if host not in hosts or (origin is not None and origin not in {f"http://{h}" for h in hosts}):
            self.json(403, {"ok": False, "error": "Studio accepts local same-origin requests only."})
            return False
        return True

    def call_worker(self, command):
        try:
            result = self.server.worker.request(command)
            self.json(200 if result.get("ok") else 400, result)
        except (RuntimeError, ValueError, UnicodeError) as exc:
            self.json(503, {"ok": False, "error": str(exc)})

    def do_GET(self):
        if not self.local_request():
            return
        if self.path == "/api/schema":
            self.call_worker("S")
        elif self.path in STATIC:
            filename, kind = STATIC[self.path]
            self.send(200, (WEB / filename).read_bytes(), kind)
        else:
            self.json(404, {"ok": False, "error": "Not found"})

    def do_POST(self):
        if not self.local_request():
            return
        if self.path not in {"/api/query", "/api/benchmark"}:
            self.json(404, {"ok": False, "error": "Not found"})
            return
        if self.headers.get_content_type() != "application/json":
            self.json(415, {"ok": False, "error": "Use application/json"})
            return
        try:
            n = int(self.headers.get("Content-Length", "-1"))
            if not 0 <= n <= MAX_BODY:
                raise ValueError("Request too large or missing Content-Length")
            payload = json.loads(self.rfile.read(n))
            if not isinstance(payload, dict):
                raise ValueError("Expected a JSON object")
            if self.path == "/api/query":
                sql = payload.get("sql")
                if not isinstance(sql, str) or not sql.strip():
                    raise ValueError("Enter one SQL-like statement")
                encoded = sql.strip().encode("utf-8")
                if len(encoded) > 16384 or b"\x00" in encoded:
                    raise ValueError("Query must be at most 16 KiB and contain no NUL bytes")
                command = "Q" + encoded.hex()
            else:
                command = "B"
        except (ValueError, UnicodeError) as exc:
            self.json(400, {"ok": False, "error": str(exc)})
            return
        self.call_worker(command)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--database", type=Path, default=ROOT / "studio.db")
    parser.add_argument("--binary", type=Path, default=ROOT / "minidb")
    args = parser.parse_args()
    def stop(signum, frame):
        raise KeyboardInterrupt
    signal.signal(signal.SIGTERM, stop)
    binary = args.binary.resolve()
    if not binary.is_file() or not os.access(binary, os.X_OK):
        parser.error("Build the C++ engine first: make CXX=clang++")
    database = args.database.resolve()
    # Reserve the port before starting the worker; do not launch twice against the same database.
    with ThreadingHTTPServer(("127.0.0.1", args.port), Handler) as server:
        worker = Worker(binary, database)
        server.worker = worker
        try:
            print(f"MiniDB Studio: http://127.0.0.1:{server.server_address[1]}", flush=True)
            print(f"Database: {database}\nPress Ctrl+C to stop.", flush=True)
            server.serve_forever()
        except KeyboardInterrupt:
            pass
        finally:
            worker.close()


if __name__ == "__main__":
    main()
