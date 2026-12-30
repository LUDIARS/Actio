"""Probe the real loopback server with an isolated environment and no database."""
import http.client
import json
from pathlib import Path
import secrets
import socket
import subprocess
import sys
import tempfile
import time


def probe(binary, folder):
    with socket.socket() as listener:
        listener.bind(("127.0.0.1", 0))
        port = listener.getsockname()[1]
    version = "probe-" + secrets.token_hex(8)
    env = {
        "HOME": folder, "TZ": "UTC", "SECRETS_PROVIDER": "env",
        "FRONTEND_URL": "http://127.0.0.1", "ACTIO_PORT": str(port),
        "ACTIO_LOCAL_MODE": "0", "ACTIO_BACKGROUND_JOBS": "0",
        "JWT_SECRET": secrets.token_hex(32), "EXCUBITOR_SERVICE_VERSION": version,
    }
    with subprocess.Popen([binary], cwd=folder, env=env) as server:
        try:
            deadline = time.monotonic() + 30
            while True:
                if server.poll() is not None:
                    raise RuntimeError("backend failed to start")
                try:
                    with socket.create_connection(("127.0.0.1", port), timeout=1):
                        break
                except OSError:
                    if time.monotonic() >= deadline:
                        raise
                    time.sleep(0.05)
            for path, status in (("/api/health/live", 200), ("/api/ready", 503),
                                 ("/api/health", 503), ("/api/tasks", 401)):
                trace = secrets.token_hex(12)
                conn = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
                try:
                    conn.request("GET", path, headers={"X-Request-Id": trace})
                    reply = conn.getresponse()
                    body = json.loads(reply.read())
                    print(path, reply.status, body.get("status"), body.get("db_status"), flush=True)
                    if reply.status != status or reply.getheader("X-Request-Id") != trace:
                        raise RuntimeError(f"unexpected status or request id on {path}")
                    if status == 401:
                        continue
                    if body.get("service") != "actio" or body.get("version") != version:
                        raise RuntimeError("another server answered")
                    if status == 503 and (body.get("db_status") != "disconnected"
                                          or body.get("status") != "degraded" or "db_error" in body):
                        raise RuntimeError("readiness did not report the unavailable database safely")
                finally:
                    conn.close()
        finally:
            server.terminate()
            try:
                server.wait(timeout=10)
            except subprocess.TimeoutExpired:
                server.kill()
                raise
    if server.returncode != 0:
        raise RuntimeError("unclean shutdown")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as work:
        probe(Path(sys.argv[1]).resolve(strict=True), work)
