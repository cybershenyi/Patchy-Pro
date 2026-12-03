"""Run with the path to patchy_studio_action_test. Only loopback is used."""
import json
import os
import subprocess
import sys
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

# A 1x1 opaque PNG. The two responses wait for each other to prove concurrency.
pixel = "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGP4z8AAAAMBAQDJ/pLvAAAAAElFTkSuQmCC"
requests = []
barrier = threading.Barrier(2, timeout=8)


class Model(BaseHTTPRequestHandler):
    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        requests.append((body["model"], body["n"], body["prompt"]))
        barrier.wait()
        reply = json.dumps({"data": [{"b64_json": pixel}] * body["n"]}).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(reply)))
        self.end_headers()
        self.wfile.write(reply)


with ThreadingHTTPServer(("127.0.0.1", 0), Model) as server:
    threading.Thread(target=server.serve_forever, daemon=True).start()
    environment = dict(os.environ, PATCHY_OPENAI_BASE_URL=f"http://127.0.0.1:{server.server_port}/v1",
                       OPENAI_API_KEY="loopback-test")
    try:
        subprocess.run([sys.argv[1], "--check-dispatch"], check=True, env=environment, timeout=30)
    finally:
        server.shutdown()

assert sorted(n for _, n, _ in requests) == [1, 2]
assert len({model for model, _, _ in requests}) == 2
assert all(prompt == "fixture prompt" for _, _, prompt in requests)
