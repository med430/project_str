"""rtbus.py — Python side of the framework (same bus, same messages as C).

    from rtbus import Node, ev

    node = Node("ai")                          # connect to the broker
    node.subscribe(ev.AI_REQUEST, on_request)  # fn(msg) with msg["payload"]
    node.publish(ev.AI_RISK, {...}, dest=msg["origin"])
    node.run()                                 # dispatch until Ctrl+C (or seconds=)

Python nodes are for work WITHOUT hard deadlines (AI, injection, screens,
logging): the GIL and the garbage collector make timing unpredictable.
"""
import json
import os
import signal
import socket
import sys
import time


class ev:
    """Event names: same as include/events.h."""
    DELAY_REPORTED = "DELAY_REPORTED"
    GATE_DOWN = "GATE_DOWN"
    QUEUE_UPDATE = "QUEUE_UPDATE"
    ICING_ALERT = "ICING_ALERT"
    FLIGHT_DELAY = "FLIGHT_DELAY"
    AI_REQUEST = "AI_REQUEST"
    AI_RISK = "AI_RISK"
    DECISION = "DECISION"
    GATES_STATE = "GATES_STATE"
    DEICE_DECISION = "DEICE_DECISION"
    SNAPSHOT_REQUEST = "SNAPSHOT_REQUEST"
    FLIGHT_UPDATED = "FLIGHT_UPDATED"
    GATE_UPDATED = "GATE_UPDATED"
    PAX_GROUP_UPDATED = "PAX_GROUP_UPDATED"
    DEICE_PAD_UPDATED = "DEICE_PAD_UPDATED"


def _stop(*_):
    raise KeyboardInterrupt


def now_us():
    return time.time_ns() // 1000


class Node:
    def __init__(self, name, host=None, port=None, retries=50):
        """host/port default to $RT_BROKER_HOST / $RT_BROKER_PORT, else 127.0.0.1:5000."""
        host = host or os.environ.get("RT_BROKER_HOST", "127.0.0.1")
        port = int(port or os.environ.get("RT_BROKER_PORT", 5000))
        signal.signal(signal.SIGTERM, _stop)       # docker stop -> clean exit
        self.name = name
        self._next_id = 0
        self._handlers = []
        for _ in range(retries):                 # the broker may start late
            try:
                self.sock = socket.create_connection((host, port))
                break
            except OSError:
                time.sleep(0.1)
        else:
            sys.exit(f"[{name}] cannot reach broker {host}:{port}")
        self.sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        self._buf = b""
        self.publish("HELLO", {}, dest="broker")

    def publish(self, msg_type, payload, dest="*"):
        self._next_id += 1
        msg = {"id": self._next_id, "type": msg_type, "origin": self.name,
               "dest": dest, "ts": now_us(), "payload": payload}
        self.sock.sendall((json.dumps(msg) + "\n").encode())
        return self._next_id

    def subscribe(self, msg_type, fn):
        """msg_type "*" = every message. fn(msg) gets the whole decoded message."""
        self._handlers.append((msg_type, fn))
        self.publish("SUB", {"topic": msg_type}, dest="broker")

    def run(self, seconds=None):
        """Dispatch messages for `seconds` (None or 0 = until Ctrl+C / docker stop)."""
        end = None if not seconds else time.time() + seconds
        try:
            while end is None or time.time() < end:
                self.sock.settimeout(None if end is None else max(0.01, end - time.time()))
                try:
                    data = self.sock.recv(65536)
                except socket.timeout:
                    continue
                if not data:
                    break
                self._buf += data
                while b"\n" in self._buf:
                    line, self._buf = self._buf.split(b"\n", 1)
                    if line.strip():
                        self._dispatch(json.loads(line))
        except KeyboardInterrupt:
            pass

    def _dispatch(self, msg):
        for msg_type, fn in self._handlers:
            if msg_type in ("*", msg["type"]):
                fn(msg)


def latency_ms(msg):
    """Communication latency of a received message (sender and receiver clocks)."""
    return (now_us() - msg["ts"]) / 1000
