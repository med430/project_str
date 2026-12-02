"""NODE B: AI predictor (STUB).

Usage: python3 python/ai_stub.py [host] [port]

Receives AI_REQUEST, answers AI_RISK to the sender with the same payload
plus "risk" and "infer_ms". The teammate in charge of the AI only replaces
predict() with the trained model (same inputs, same output).
"""
import math
import sys
import time

from rtbus import Node, ev

HOST = sys.argv[1] if len(sys.argv) > 1 else "127.0.0.1"
PORT = int(sys.argv[2]) if len(sys.argv) > 2 else 5000


def predict(p):
    """FAKE model: risk grows when the connection time is shorter than needed."""
    needed = 25 + p.get("queue_min", 10)          # walking + security queue
    return 1 / (1 + math.exp(-(needed - p.get("conn_min", 60))))


def on_request(msg):
    p = msg["payload"]
    start = time.perf_counter()
    risk = predict(p)
    p["risk"] = round(risk, 3)
    p["infer_ms"] = round((time.perf_counter() - start) * 1000, 3)
    node.publish(ev.AI_RISK, p, dest=msg["origin"])
    print(f"[ai] {p.get('flight')} risk={risk:.2f} ({p['infer_ms']} ms)", flush=True)


node = Node("ai", HOST, PORT)
node.subscribe(ev.AI_REQUEST, on_request)
print(f"[ai] connected to {HOST}:{PORT}", flush=True)
node.run()
