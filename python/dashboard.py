"""Local web dashboard for observing and injecting airport events."""
import json
import logging
import math
import os
import threading
import time
from collections import deque
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlparse

from entities import Flight, Gate, load, to_dict
from rtbus import Node, ev


ROOT = Path(__file__).resolve().parent.parent
WEB_ROOT = ROOT / "web"
MAX_BODY_BYTES = 4096
MAX_DELAY_MIN = 1440
MAX_QUEUE_PEOPLE = 10000

logging.basicConfig(
    level=logging.INFO,
    format="%(asctime)s [dashboard] %(levelname)s %(message)s",
)


class DashboardState:
    def __init__(self, flights=None, gates=None):
        flights = flights if flights is not None else load(str(ROOT / "data" / "flights.csv"), Flight)
        gates = gates if gates is not None else load(str(ROOT / "data" / "gates.json"), Gate)
        self.lock = threading.RLock()
        self.flights = {flight.id: to_dict(flight) for flight in flights}
        self.gates = {gate.id: to_dict(gate) for gate in gates}
        self.events = deque(maxlen=100)
        self.decisions = deque(maxlen=20)
        self.queue_people = None
        self.last_event_at = None
        self.broker_connected = False
        self.started_at = time.monotonic()
        self.publisher = None

    def receive(self, msg):
        msg_type = msg.get("type", "")
        payload = msg.get("payload", {})
        if not isinstance(payload, dict):
            return

        received_at = datetime.now().astimezone().isoformat(timespec="seconds")
        event = {
            "type": msg_type,
            "origin": msg.get("origin", ""),
            "payload": payload,
            "received_at": received_at,
        }

        with self.lock:
            self.broker_connected = True
            self.last_event_at = received_at

            if msg_type == ev.FLIGHT_UPDATED:
                flight_id = payload.get("id")
                if isinstance(flight_id, str) and flight_id:
                    self.flights[flight_id] = dict(payload)
            elif msg_type == ev.GATE_UPDATED:
                gate_id = payload.get("id")
                if isinstance(gate_id, str) and gate_id:
                    self.gates[gate_id] = dict(payload)
            elif msg_type == ev.GATES_STATE:
                for gate_id, gate_state in payload.items():
                    if gate_id in self.gates and isinstance(gate_state, dict):
                        self.gates[gate_id].update(gate_state)
                    elif gate_id in self.gates and isinstance(gate_state, str):
                        if gate_state in ("FREE", "DOWN", "BUSY"):
                            self.gates[gate_id]["state"] = gate_state
                            if gate_state in ("FREE", "DOWN"):
                                self.gates[gate_id]["flight"] = ""
                        else:
                            self.gates[gate_id]["state"] = "BUSY"
                            self.gates[gate_id]["flight"] = gate_state
            elif msg_type == ev.QUEUE_UPDATE and payload.get("zone") == "security":
                people = payload.get("people")
                if isinstance(people, int) and not isinstance(people, bool):
                    self.queue_people = people
            elif msg_type == ev.DECISION:
                self.decisions.appendleft(event)

            if msg_type not in ("SUB", "HELLO", "SNAPSHOT_REQUEST", ev.GATES_STATE):
                self.events.appendleft(event)

    def snapshot(self):
        with self.lock:
            e2e_values = []
            for event in self.decisions:
                value = event["payload"].get("e2e_ms")
                if isinstance(value, (int, float)) and math.isfinite(value) and value >= 0:
                    e2e_values.append(value)
            return {
                "broker_connected": self.broker_connected,
                "last_event_at": self.last_event_at,
                "uptime_seconds": round(time.monotonic() - self.started_at),
                "queue_people": self.queue_people,
                "flights": sorted((dict(row) for row in self.flights.values()), key=lambda row: row["id"]),
                "gates": sorted((dict(row) for row in self.gates.values()), key=lambda row: row["id"]),
                "events": list(self.events),
                "decisions": list(self.decisions),
                "average_e2e_ms": round(sum(e2e_values) / len(e2e_values), 2) if e2e_values else None,
            }

    def send_event(self, msg_type, payload):
        if not isinstance(payload, dict):
            raise ValueError("payload must be a JSON object")

        with self.lock:
            if msg_type == ev.DELAY_REPORTED:
                flight = payload.get("flight")
                delay = payload.get("delay_min")
                if not isinstance(flight, str) or flight not in self.flights:
                    raise ValueError("select a known flight")
                if isinstance(delay, bool) or not isinstance(delay, int) or not 0 <= delay <= MAX_DELAY_MIN:
                    raise ValueError(f"delay_min must be an integer from 0 to {MAX_DELAY_MIN}")
                clean_payload = {"flight": flight, "delay_min": delay}
            elif msg_type == ev.GATE_DOWN:
                gate = payload.get("gate")
                if not isinstance(gate, str) or gate not in self.gates:
                    raise ValueError("select a known gate")
                clean_payload = {"gate": gate}
            elif msg_type == ev.QUEUE_UPDATE:
                people = payload.get("people")
                if isinstance(people, bool) or not isinstance(people, int) or not 0 <= people <= MAX_QUEUE_PEOPLE:
                    raise ValueError(f"people must be an integer from 0 to {MAX_QUEUE_PEOPLE}")
                clean_payload = {"zone": "security", "people": people}
            else:
                raise ValueError("unsupported event type")

            if self.publisher is None:
                raise RuntimeError("event publisher is not ready")
            return self.publisher.publish(msg_type, clean_payload)


def make_handler(state):
    class DashboardHandler(BaseHTTPRequestHandler):
        def _send(self, status, content_type, body):
            self.send_response(status)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.send_header(
                "Content-Security-Policy",
                "default-src 'self'; script-src 'self'; style-src 'self'; "
                "connect-src 'self'; img-src 'self' data:; object-src 'none'; base-uri 'none'",
            )
            self.end_headers()
            self.wfile.write(body)

        def _send_json(self, status, data):
            body = json.dumps(data, ensure_ascii=False, allow_nan=False).encode("utf-8")
            self._send(status, "application/json; charset=utf-8", body)

        def do_GET(self):
            path = urlparse(self.path).path
            if path == "/api/state":
                self._send_json(200, state.snapshot())
                return

            assets = {
                "/": ("index.html", "text/html; charset=utf-8"),
                "/index.html": ("index.html", "text/html; charset=utf-8"),
                "/app.js": ("app.js", "text/javascript; charset=utf-8"),
                "/style.css": ("style.css", "text/css; charset=utf-8"),
            }
            asset = assets.get(path)
            if asset is None:
                self._send_json(404, {"error": "not found"})
                return
            filename, content_type = asset
            try:
                body = (WEB_ROOT / filename).read_bytes()
            except OSError:
                logging.exception("could not read dashboard asset %s", filename)
                self._send_json(500, {"error": "dashboard asset unavailable"})
                return
            self._send(200, content_type, body)

        def do_POST(self):
            if urlparse(self.path).path != "/api/events":
                self._send_json(404, {"error": "not found"})
                return
            try:
                length = int(self.headers.get("Content-Length", "0"))
            except ValueError:
                self._send_json(400, {"error": "invalid Content-Length"})
                return
            if length <= 0 or length > MAX_BODY_BYTES:
                self._send_json(413, {"error": f"request body must be 1 to {MAX_BODY_BYTES} bytes"})
                return
            try:
                request = json.loads(self.rfile.read(length))
                if not isinstance(request, dict):
                    raise ValueError("request must be a JSON object")
                event_id = state.send_event(request.get("type"), request.get("payload"))
            except (json.JSONDecodeError, UnicodeDecodeError, ValueError) as exc:
                self._send_json(400, {"error": str(exc)})
                return
            except RuntimeError as exc:
                self._send_json(503, {"error": str(exc)})
                return
            self._send_json(202, {"accepted": True, "id": event_id})

    return DashboardHandler


def main():
    host = os.environ.get("DASHBOARD_HOST", "0.0.0.0")
    port = int(os.environ.get("DASHBOARD_PORT", "8080"))
    state = DashboardState()
    observer = Node("dashboard")
    observer.subscribe("*", state.receive)
    observer.publish("SNAPSHOT_REQUEST", {"entity": "flight"})
    observer.publish("SNAPSHOT_REQUEST", {"entity": "gate"})
    state.publisher = Node("dashboard-injector")

    def receive_events():
        try:
            observer.run()
        finally:
            with state.lock:
                state.broker_connected = False
            logging.error("broker event connection stopped")

    threading.Thread(target=receive_events, name="dashboard-broker", daemon=True).start()
    server = ThreadingHTTPServer((host, port), make_handler(state))
    logging.info("serving on http://%s:%d", host, port)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        logging.info("shutting down")
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
