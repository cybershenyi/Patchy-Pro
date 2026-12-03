"""Exercise two simultaneous masked edits and one retry using a local Images endpoint."""
import json
import os
import subprocess
import sys
import threading
import time
from email import policy
from email.parser import BytesParser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

pixel = "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGP4z8AAAAMBAQDJ/pLvAAAAAElFTkSuQmCC"
sent = {}
second = threading.Event()


class Service(BaseHTTPRequestHandler):
    def do_POST(self):
        assert self.path == "/v1/images/edits"
        body = self.rfile.read(int(self.headers["Content-Length"]))
        header = f"Content-Type: {self.headers['Content-Type']}\r\n\r\n".encode()
        parts = BytesParser(policy=policy.default).parsebytes(header + body)
        fields = [(p.get_param("name", header="content-disposition"), p.get_payload(decode=True))
                  for p in parts.iter_parts()]
        title = dict(fields)["prompt"].decode().splitlines()[0]
        sent[title] = [(k, data) for k, data in fields if k != "prompt"]
        if title == "first":
            assert second.wait(8)
            time.sleep(1.8)
        elif title == "second":
            second.set()
        reply = json.dumps({"data": [{"b64_json": pixel}]}).encode()
        self.send_response(200)
        self.send_header("Content-Length", str(len(reply)))
        self.end_headers()
        self.wfile.write(reply)


with ThreadingHTTPServer(("127.0.0.1", 0), Service) as server:
    threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        subprocess.run([sys.argv[1], "--check-selection-tasks"], check=True, timeout=55,
                       env=dict(os.environ, PATCHY_OPENAI_BASE_URL=f"http://127.0.0.1:{server.server_port}/v1",
                                OPENAI_API_KEY="loopback-test"))
    finally:
        server.shutdown()
assert set(sent) == {"first", "second", "revised"}
assert sent["first"] != sent["second"]
assert sent["first"] == sent["revised"], "retry must reuse every submitted pixel, mask and option"
