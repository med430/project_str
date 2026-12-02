"""inject.py — send events into the running system.

Play a scenario file (one event per line, timed from the start):
    python3 python/inject.py data/scenario.jsonl
    line format: {"at_ms": 1000, "type": "DELAY_REPORTED", "payload": {...}, "dest": "*"}

Send one event now (e.g. the professor's live demo):
    python3 python/inject.py --event DELAY_REPORTED '{"flight":"TU701","delay_min":25}'

Options: --host 127.0.0.1 --port 5000
"""
import argparse
import json
import time

from rtbus import Node

ap = argparse.ArgumentParser()
ap.add_argument("scenario", nargs="?")
ap.add_argument("--event", nargs=2, metavar=("TYPE", "PAYLOAD_JSON"))
ap.add_argument("--host", default="127.0.0.1")
ap.add_argument("--port", type=int, default=5000)
args = ap.parse_args()

node = Node("inject", args.host, args.port)

if args.event:
    node.publish(args.event[0], json.loads(args.event[1]))
    print(f"[inject] sent {args.event[0]} {args.event[1]}", flush=True)
elif args.scenario:
    with open(args.scenario) as f:
        steps = [json.loads(l) for l in f if l.strip() and not l.lstrip().startswith("#")]
    steps.sort(key=lambda s: s.get("at_ms", 0))
    start = time.monotonic()
    for s in steps:
        delay = start + s.get("at_ms", 0) / 1000 - time.monotonic()
        if delay > 0:
            time.sleep(delay)
        node.publish(s["type"], s.get("payload", {}), s.get("dest", "*"))
        print(f"[inject] t={s.get('at_ms', 0):5} ms  {s['type']} {json.dumps(s.get('payload', {}))}",
              flush=True)
else:
    ap.error("give a scenario file or --event TYPE PAYLOAD")
time.sleep(0.2)   # let the last message leave before closing
