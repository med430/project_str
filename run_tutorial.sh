#!/usr/bin/env bash
# DEMO 2 — the tutorial feature (examples/deicing_node.c, docs/TUTORIAL.md).
#
# 2 de-icing pads, 3 planes ask at once: two get a pad, the third WAITs,
# then gets one when a pad is freed. flight_node runs too, because the
# de-icing node keeps a replica of its flights.
set -e
cd "$(dirname "$0")"
PORT=${PORT:-5001}
RUN=3

[ -x build/deicing_node ] || make

./build/broker "$PORT" > /tmp/str_tutorial_broker.log & BROKER=$!
sleep 0.2
./build/flight_node 127.0.0.1 "$PORT" $RUN > /dev/null & FLT=$!
./build/deicing_node 127.0.0.1 "$PORT" $RUN & DEI=$!
sleep 0.4
python3 python/inject.py data/tutorial.jsonl --port "$PORT"

wait "$DEI" "$FLT"
kill "$BROKER" 2>/dev/null || true
