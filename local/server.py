<<<<<<< HEAD
"""Server dashboard Auto Fire Pult (tanpa dependensi, cukup Python 3).

Jalankan:  python server.py            (port 8000)
ESP32 mengirim POST JSON ke  http://<IP-PC>:8000/api/status
Dashboard dibuka di          http://localhost:8000
"""
import json
import os
import sys
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HERE = os.path.dirname(os.path.abspath(__file__))
PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8000

state = {"state": "UNKNOWN", "auto": None, "flame": False,
         "fire_count": 0, "uptime_s": 0, "last_seen": None}
events = []      # log kejadian terbaru (maks 100)
history = []     # riwayat status untuk grafik (maks 120)


def log(kind, msg):
    events.insert(0, {"t": time.time(), "kind": kind, "msg": msg})
    del events[100:]


def update(d):
    prev = dict(state)
    for k in ("state", "auto", "flame", "fire_count", "uptime_s"):
        if k in d:
            state[k] = d[k]
    state["last_seen"] = time.time()
    if prev["last_seen"] is None:
        log("info", "ESP32 terhubung ke dashboard")
    if state["flame"] and not prev["flame"]:
        log("flame", "API TERDETEKSI oleh kamera")
    if state["fire_count"] > (prev["fire_count"] or 0):
        log("fire", "Auto Fire Pult menembak (total %d)" % state["fire_count"])
    if prev["state"] != state["state"] and prev["state"] != "UNKNOWN":
        log("info", "State berubah: %s -> %s" % (prev["state"], state["state"]))
    history.append({"t": state["last_seen"], "flame": 1 if state["flame"] else 0,
                    "ready": 1 if state["state"] == "READY" else 0})
    del history[:-120]


class H(BaseHTTPRequestHandler):
    def _send(self, code, body, ctype="application/json"):
        if isinstance(body, (dict, list)):
            body = json.dumps(body)
        data = body.encode() if isinstance(body, str) else body
        self.send_response(code)
        self.send_header("Content-Type", ctype + "; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Access-Control-Allow-Origin", "*")
        self.end_headers()
        self.wfile.write(data)

    def do_OPTIONS(self):
        self.send_response(204)
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Headers", "Content-Type")
        self.end_headers()

    def do_GET(self):
        if self.path.split("?")[0] in ("/", "/index.html"):
            with open(os.path.join(HERE, "..", "public", "index.html"), "rb") as f:
                self._send(200, f.read(), "text/html")
        elif self.path.startswith("/api/status"):
            self._send(200, {"now": time.time(), "status": state,
                             "events": events[:30], "history": history})
        else:
            self._send(404, {"error": "not found"})

    def do_POST(self):
        if not self.path.startswith("/api/status"):
            return self._send(404, {"error": "not found"})
        try:
            n = int(self.headers.get("Content-Length", 0))
            update(json.loads(self.rfile.read(n) or b"{}"))
            self._send(200, {"ok": True})
        except Exception as e:
            self._send(400, {"error": str(e)})

    def log_message(self, *a):
        pass


if __name__ == "__main__":
    print("Dashboard Auto Fire Pult: http://localhost:%d" % PORT)
    print("Isi DASH_URL di firepult_main.ino dengan http://<IP-PC>:%d/api/status" % PORT)
    ThreadingHTTPServer(("0.0.0.0", PORT), H).serve_forever()
=======
"""Server dashboard Auto Fire Pult (tanpa dependensi, cukup Python 3).

Jalankan:  python server.py            (port 8000)
ESP32 mengirim POST JSON ke  http://<IP-PC>:8000/api/status
Dashboard dibuka di          http://localhost:8000
"""
import json
import os
import sys
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HERE = os.path.dirname(os.path.abspath(__file__))
PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8000

state = {"state": "UNKNOWN", "auto": None, "flame": False,
         "fire_count": 0, "uptime_s": 0, "last_seen": None}
events = []      # log kejadian terbaru (maks 100)
history = []     # riwayat status untuk grafik (maks 120)


def log(kind, msg):
    events.insert(0, {"t": time.time(), "kind": kind, "msg": msg})
    del events[100:]


def update(d):
    prev = dict(state)
    for k in ("state", "auto", "flame", "fire_count", "uptime_s"):
        if k in d:
            state[k] = d[k]
    state["last_seen"] = time.time()
    if prev["last_seen"] is None:
        log("info", "ESP32 terhubung ke dashboard")
    if state["flame"] and not prev["flame"]:
        log("flame", "API TERDETEKSI oleh kamera")
    if state["fire_count"] > (prev["fire_count"] or 0):
        log("fire", "Auto Fire Pult menembak (total %d)" % state["fire_count"])
    if prev["state"] != state["state"] and prev["state"] != "UNKNOWN":
        log("info", "State berubah: %s -> %s" % (prev["state"], state["state"]))
    history.append({"t": state["last_seen"], "flame": 1 if state["flame"] else 0,
                    "ready": 1 if state["state"] == "READY" else 0})
    del history[:-120]


class H(BaseHTTPRequestHandler):
    def _send(self, code, body, ctype="application/json"):
        if isinstance(body, (dict, list)):
            body = json.dumps(body)
        data = body.encode() if isinstance(body, str) else body
        self.send_response(code)
        self.send_header("Content-Type", ctype + "; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Access-Control-Allow-Origin", "*")
        self.end_headers()
        self.wfile.write(data)

    def do_OPTIONS(self):
        self.send_response(204)
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Headers", "Content-Type")
        self.end_headers()

    def do_GET(self):
        if self.path.split("?")[0] in ("/", "/index.html"):
            with open(os.path.join(HERE, "..", "public", "index.html"), "rb") as f:
                self._send(200, f.read(), "text/html")
        elif self.path.startswith("/api/status"):
            self._send(200, {"now": time.time(), "status": state,
                             "events": events[:30], "history": history})
        else:
            self._send(404, {"error": "not found"})

    def do_POST(self):
        if not self.path.startswith("/api/status"):
            return self._send(404, {"error": "not found"})
        try:
            n = int(self.headers.get("Content-Length", 0))
            update(json.loads(self.rfile.read(n) or b"{}"))
            self._send(200, {"ok": True})
        except Exception as e:
            self._send(400, {"error": str(e)})

    def log_message(self, *a):
        pass


if __name__ == "__main__":
    print("Dashboard Auto Fire Pult: http://localhost:%d" % PORT)
    print("Isi DASH_URL di firepult_main.ino dengan http://<IP-PC>:%d/api/status" % PORT)
    ThreadingHTTPServer(("0.0.0.0", PORT), H).serve_forever()
>>>>>>> ea4c62050922231b50725a5223f7da5fd06f83f5
