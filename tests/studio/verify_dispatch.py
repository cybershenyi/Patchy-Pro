"""Run with the path to patchy_studio_action_test. Only loopback is used."""
from email import policy
from email.parser import BytesParser
import json
import os
import subprocess
import sys
import threading
import tempfile
import time
from pathlib import Path
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

# A 1x1 opaque PNG. The two responses wait for each other to prove concurrency.
pixel = "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGP4z8AAAAMBAQDJ/pLvAAAAAElFTkSuQmCC"
requests = []
account_headers = []
barrier = threading.Barrier(2, timeout=8)


class Model(BaseHTTPRequestHandler):
    def do_POST(self):
        data = self.rfile.read(int(self.headers["Content-Length"]))
        if self.path.endswith("/images/generations"):
            body = json.loads(data)
            assert body["prompt"] == "two separate accounts"
        else:
            assert self.path.endswith("/images/edits")
            message = BytesParser(policy=policy.default).parsebytes(
                ("Content-Type: " + self.headers["Content-Type"] + "\r\n\r\n").encode() + data)
            fields = {part.get_param("name", header="content-disposition"): part.get_payload(decode=True)
                      for part in message.iter_parts()}
            assert fields["image[]"].startswith(b"\x89PNG")
            body = {"model": fields["model"].decode(), "n": int(fields["n"]), "prompt": fields["prompt"].decode()}
        if body["prompt"] == "two separate accounts":
            account_headers.append(self.headers["Authorization"])
        else:
            requests.append((body["model"], body["n"], body["prompt"]))
        barrier.wait()
        if body["prompt"] == "in-flight cancellation":
            (handoff / "received").touch()
            deadline = time.monotonic() + 8
            while not (handoff / "release").exists() and time.monotonic() < deadline:
                time.sleep(0.03)
        reply = json.dumps({"data": [{"b64_json": pixel}] * body["n"]}).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(reply)))
        self.end_headers()
        try:
            self.wfile.write(reply)
        except (BrokenPipeError, ConnectionResetError):
            if body["prompt"] != "in-flight cancellation":
                raise


with tempfile.TemporaryDirectory() as directory, ThreadingHTTPServer(("127.0.0.1", 0), Model) as server:
    handoff = Path(directory)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    environment = dict(os.environ, PATCHY_OPENAI_BASE_URL=f"http://127.0.0.1:{server.server_port}/v1",
                       OPENAI_API_KEY="loopback-test", PATCHY_TEST_DEALER_HANDOFF=directory)
    try:
        subprocess.run([sys.argv[1], "--check-dispatch"], check=True, env=environment, timeout=30)
        subprocess.run([sys.argv[1], "--check-named-accounts"], check=True, env=environment, timeout=25)
    finally:
        server.shutdown()

assert sorted(n for _, n, _ in requests) == [1, 1, 2, 2]
assert len({model for model, _, _ in requests}) == 2
assert [prompt for _, _, prompt in requests] == ["fixture prompt"] * 2 + ["in-flight cancellation"] * 2

assert sorted(account_headers) == ["Bearer test-account-first", "Bearer test-account-second"]
