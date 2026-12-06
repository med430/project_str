"""inject.py — send events into the running system.

Play a scenario file (one event per line, timed from the start):
    python3 python/inject.py data/scenario.jsonl
    line format: {"at_ms": 1000, "type": "DELAY_REPORTED", "payload": {...}, "dest": "*"}

Send one event now (e.g. the professor's live demo), no JSON to type:
    python3 python/inject.py --delay TU701 25        # DELAY_REPORTED
    python3 python/inject.py --gate-down G12          # GATE_DOWN
    python3 python/inject.py --queue 150              # QUEUE_UPDATE (security)
    python3 python/inject.py --icing TU702            # ICING_ALERT
Any event:
    python3 python/inject.py --event DELAY_REPORTED '{"flight":"TU701","delay_min":25}'

Broker: --host/--port, else $RT_BROKER_HOST/$RT_BROKER_PORT, else 127.0.0.1:5000
"""
import argparse
import json
import time

from rtbus import Node, ev

ap = argparse.ArgumentParser(description="Send events into the running system.")
ap.add_argument("scenario", nargs="?", help="a .jsonl scenario file to play")
ap.add_argument("--delay", nargs=2, metavar=("FLIGHT", "MINUTES"))
ap.add_argument("--gate-down", metavar="GATE")
ap.add_argument("--queue", type=int, metavar="PEOPLE")
ap.add_argument("--icing", metavar="FLIGHT")
ap.add_argument("--event", nargs=2, metavar=("TYPE", "PAYLOAD_JSON"))
ap.add_argument("--host")
ap.add_argument("--port", type=int)
args = ap.parse_args()

one = []                                   # single events given on the command line
if args.delay:
    one.append((ev.DELAY_REPORTED, {"flight": args.delay[0], "delay_min": int(args.delay[1])}))
if args.gate_down:
    one.append((ev.GATE_DOWN, {"gate": args.gate_down}))
if args.queue is not None:
    one.append((ev.QUEUE_UPDATE, {"zone": "security", "people": args.queue}))
if args.icing:
    one.append((ev.ICING_ALERT, {"flight": args.icing, "temp_c": -3}))
if args.event:
    one.append((args.event[0], json.loads(args.event[1])))
if not one and not args.scenario:
    ap.error("give a scenario file, or --delay / --gate-down / --queue / --icing / --event")

node = Node("inject", args.host, args.port)

for msg_type, payload in one:
    node.publish(msg_type, payload)
    print(f"[inject] sent {msg_type} {json.dumps(payload)}", flush=True)

if args.scenario:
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
time.sleep(0.2)   # let the last message leave before closing
