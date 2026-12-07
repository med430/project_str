#!/bin/sh
# Milestone 7: message load and communication time (see tests/bus_bench.c).
#
#   ./run_bench.sh                    everything on this machine
#   ./run_bench.sh serve              2-PC test, 1st PC: broker + echo node
#   ./run_bench.sh 192.168.1.10       2-PC test, 2nd PC: ping the 1st PC
#
# Optional after that: rates and seconds, e.g.  ./run_bench.sh local 10,100 5
cd "$(dirname "$0")"
PORT=5000
WHERE=${1:-local}
RATES=${2:-10,100,1000,10000}
SECS=${3:-3}

# the broker logs every message it forwards: thrown away here, at 10 000 msg/s
# printing them would measure the terminal, not the bus.
case "$WHERE" in
  serve)
    ./build/broker $PORT > /dev/null &
    sleep 0.3
    exec ./build/bus_bench echo 127.0.0.1 $PORT ;;
  local)
    ./build/broker $PORT > /dev/null &
    B=$!
    sleep 0.3
    ./build/bus_bench echo 127.0.0.1 $PORT > /dev/null &
    E=$!
    trap 'kill $E $B 2>/dev/null' EXIT
    ./build/bus_bench ping 127.0.0.1 $PORT "$RATES" "$SECS" ;;
  *)
    exec ./build/bus_bench ping "$WHERE" $PORT "$RATES" "$SECS" ;;
esac
