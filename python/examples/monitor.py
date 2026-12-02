"""monitor.py — example Python node: watches everything, keeps replicas.

Usage: python3 python/examples/monitor.py [seconds]

Shows the 3 things a Python node usually does:
  1. subscribe to events      node.subscribe("*", fn)
  2. keep a replica of shared data (Replica: snapshot + *_UPDATED events)
  3. publish nothing critical: screens, logs, statistics (no hard deadline)
A frontend bridge would look exactly like this, forwarding to a web page.
"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
from entities import Flight, Gate, Replica          # noqa: E402
from rtbus import Node, ev, latency_ms              # noqa: E402

SECONDS = float(sys.argv[1]) if len(sys.argv) > 1 else 5

node = Node("monitor")
flights = Replica(node, Flight)      # always up to date, read locally
gates = Replica(node, Gate)

SHOW = {ev.DELAY_REPORTED, ev.GATE_DOWN, ev.FLIGHT_DELAY, ev.AI_RISK, ev.DECISION,
        ev.ICING_ALERT, ev.DEICE_DECISION}


def on_any(msg):
    if msg["type"] in SHOW:
        print(f"[monitor] {msg['type']:<15} from {msg['origin']:<9} "
              f"({latency_ms(msg):.2f} ms on the wire)", flush=True)


node.subscribe("*", on_any)
node.run(seconds=SECONDS)

print("\n[monitor] final state seen by this node (replicas):")
for f in flights.rows.values():
    print(f"  {f.id}: delay {f.delay_min:>2} min, gate {f.gate:<4} {f.status}")
for g in gates.rows.values():
    print(f"  {g.id}: {g.state:<5} {g.flight}")
