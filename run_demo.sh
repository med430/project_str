#!/usr/bin/env bash
# DEMO 1 — the airport system, end to end.
#
#   broker  <-  flight_node (C, owns flights)       reads data/flights.csv
#           <-  decision_node (C, owns gates)       reads data/gates.json
#           <-  ai_stub.py (Python, connection-risk model, docs/AI.md)
#           <-  monitor.py (Python, watches + replicas)
#           <-  inject.py plays data/scenario.jsonl (G12 down, TU701/702/703 delayed)
#
# Usage: ./run_demo.sh [scenario.jsonl]
# Several machines: run ./build/broker on one, pass its IP to every node.
set -e
cd "$(dirname "$0")"
PORT=${PORT:-5000}
SCENARIO=${1:-data/scenario.jsonl}
RUN=4

[ -x build/broker ] || make

./build/broker "$PORT" > /tmp/str_broker.log & BROKER=$!
sleep 0.2
python3 python/ai_stub.py 127.0.0.1 "$PORT" & AI=$!
./build/decision_node 127.0.0.1 "$PORT" $RUN & DEC=$!
./build/flight_node 127.0.0.1 "$PORT" $RUN & FLT=$!
python3 python/examples/monitor.py $RUN & MON=$!
sleep 0.5
python3 python/inject.py "$SCENARIO" --port "$PORT"

wait "$DEC" "$FLT" "$MON"
kill "$AI" "$BROKER" 2>/dev/null || true
echo
echo "Full event timeline (broker log): /tmp/str_broker.log"
