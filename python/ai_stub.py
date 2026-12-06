"""NODE B: AI predictor — connection-risk model (milestone 2).

Usage: python3 python/ai_stub.py [host] [port]

Receives AI_REQUEST, answers AI_RISK to the sender with the same payload
plus "risk", "threshold" (risk >= threshold -> hold the connection) and
"infer_ms".

Model: gradient-boosted trees trained on REAL connections rebuilt from US
flight records (ai/build_dataset.py, ai/train.py), loaded from ai/model.json
and run in pure Python (no ML library at run time, ~25 us per prediction).
Inputs: the AI_REQUEST payload (delay_min, conn_min, queue_min) + the flight
replica (scheduled hour) + gate state (GATE_DOWN events / gate replica).
See python/risk_model.py:features_from_payload and docs/AI.md.
If ai/model.json is missing, the old fake formula is used (run ai/train.py).
"""
import math
import sys
import time

from entities import Flight, Gate, Replica
from rtbus import Node, ev

HOST = sys.argv[1] if len(sys.argv) > 1 else None     # None = $RT_BROKER_HOST or local
PORT = int(sys.argv[2]) if len(sys.argv) > 2 else None

try:
    from risk_model import RiskModel, features_from_payload
    MODEL = RiskModel()
    print(f"[ai] model: {MODEL.kind}, trained on real BTS connections, threshold {MODEL.threshold}", flush=True)
except (OSError, ValueError, KeyError) as e:
    MODEL = None
    print(f"[ai] WARNING: no trained model ({e}) -> fake formula. Run: python3 ai/train.py", flush=True)

GATES_DOWN = set()


def gate_is_down(gate):
    g = gates.get(gate)
    return gate in GATES_DOWN or (g is not None and g.state == "DOWN")


def predict(p):
    """Returns (risk, threshold)."""
    if MODEL is not None:
        x = features_from_payload(p, gate_is_down(p.get("gate", "")), flights.get(p.get("flight", "")))
        return MODEL.predict(x), MODEL.threshold
    needed = 25 + p.get("queue_min", 10)          # old fake formula
    return 1 / (1 + math.exp(-(needed - p.get("conn_min", 60)))), 0.70


def on_gate_down(msg):
    GATES_DOWN.add(msg["payload"].get("gate", ""))


def on_request(msg):
    p = msg["payload"]
    start = time.perf_counter()
    risk, threshold = predict(p)
    p["risk"] = round(risk, 3)
    p["threshold"] = threshold
    p["infer_ms"] = round((time.perf_counter() - start) * 1000, 3)
    node.publish(ev.AI_RISK, p, dest=msg["origin"])
    print(f"[ai] {p.get('flight')} risk={p['risk']} (hold if >= {threshold}) ({p['infer_ms']} ms)", flush=True)


node = Node("ai", HOST, PORT)
flights = Replica(node, Flight)
gates = Replica(node, Gate)
node.subscribe(ev.GATE_DOWN, on_gate_down)
node.subscribe(ev.AI_REQUEST, on_request)
print("[ai] connected", flush=True)
node.run()
