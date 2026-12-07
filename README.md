# AI Smart Airport — real-time framework

Projet Systèmes Temps Réel, GL4 INSAT. A small framework for building the
airport system as **independent nodes** (C or Python) that exchange **events**
through a broker, with real-time tasks, protected resources, shared data loaded
from files, and a scheduling simulator.

## Quick start (Linux, WSL or Kali)

```bash
make                    # builds everything into build/
./run_demo.sh           # DEMO 1: the airport scenario, end to end
./run_tutorial.sh       # DEMO 2: the de-icing feature from the tutorial
./build/schedsim sched/examples/airport.txt --compare    # RM vs DM vs EDF vs LLF
./build/ai_sched        # milestone 6: fixed order vs AI order, measured
```

Needs `gcc`, `make`, `python3`. Optional: `sudo` for real-time priorities
(`sudo ./build/inversion_live`).

## Run with Docker on Windows

Install and start Docker Desktop with the WSL 2 backend, then in PowerShell
from this project folder run (`.\str` with no argument lists every command):

```powershell
.\str build             # build the image (again after every code change)
.\str demo              # DEMO 1, everything in one container
.\str tutorial          # DEMO 2
.\str up                # distributed: one container per node, until Ctrl+C
.\str inject            # 2nd window: play data/scenario.jsonl into "up"
.\str inject --delay TU701 25      # or one live event (--gate-down, --queue, --icing)
.\str down              # remove the "up" containers
.\str bench             # M7: round-trip time at 10 to 10 000 messages/s
.\str bench serve       # 2-PC test, 1st PC: broker + echo node (port 5000)
.\str bench 192.168.1.10           # 2-PC test, 2nd PC: measure against the 1st
```

While the distributed system is running, open
[`http://localhost:8080`](http://localhost:8080) for the airport dashboard.
It shows live flights, gates, queue updates, decisions and event-to-decision
times. Its controls send the same delay, gate-down and queue events as
`.\str inject`. The dashboard is local to this PC and is not part of the
real-time decision path.

For the 16-flight burst experiment, start from a fresh stack and run
`docker compose run --rm inject data/scenario_overload.jsonl`. Compose grants
`SYS_NICE` to node containers so task threads can request `SCHED_FIFO`; if the
runtime reports that real-time privileges are unavailable, it falls back to
`SCHED_OTHER`. See [docs/FINAL_REPORT.md](docs/FINAL_REPORT.md) for measured
results and the presentation walkthrough.

Without `str.cmd` (macOS, Linux): `docker build -t str-airport .`,
`docker run --rm str-airport`, `docker compose up`,
`docker compose run --rm inject`. Port 5000 is published by `up`, so a node
on another PC can join with this PC's IP.

## How it fits together

```
 flight_node (C)      decision_node (C)      ai_stub.py      monitor.py    inject.py
 owns flights         owns gates             fake model      replicas      scenario
       \                    |                    |               |            /
        +---------------- broker (TCP, one JSON line per message) -----------+
```

- Every node opens one socket to the broker and subscribes to event types.
- Data (flights, gates, ...) is defined once in `include/entities.def`, loaded
  from `data/*.csv|json|jsonl`, owned by one node and replicated in the others.
- Real-time work runs in tasks (periodic or sporadic) with deadlines that are
  measured; shared resources are protected (semaphore + mutex, PIP/PCP).

## Demo 1 — what happens (`./run_demo.sh`)

1. `inject.py` plays `data/scenario.jsonl`: security queue = 120, gate G12 down,
   TU701 / TU702 / TU703 delayed.
2. `flight_node` updates its flights and its periodic monitor (T = 100 ms)
   publishes `FLIGHT_DELAY`.
3. `decision_node` asks the AI, gets the risk, reserves a new gate under the
   semaphore, decides `HOLD_CONNECTION` or `NO_HOLD`.
4. Every node's replica converges: the monitor prints the final state.
   The event→decision time and per-task statistics are printed at the end.

Try the professor's live demo while it runs:
`python3 python/inject.py --event DELAY_REPORTED '{"flight":"TU701","delay_min":25}'`

## Folder layout

| Folder | Content |
| --- | --- |
| `include/`, `src/` | The framework (C library `build/librtair.a`) |
| `include/entities.def` | **The data model** — edit here to add data |
| `include/events.h` | Every event name |
| `broker/` | The message router |
| `nodes/` | The airport nodes (flight, decision) |
| `examples/` | The tutorial node (de-icing) |
| `python/` | `rtbus.py` (Python nodes), `entities.py` (generated), `inject.py`, AI node (`ai_stub.py` + `risk_model.py`), examples |
| `ai/` | Real dataset builder (BTS flights), training, trained model (`model.json`), results |
| `data/` | Data files and scenarios |
| `sched/examples/` | Task sets for the scheduling simulator |
| `tests/` | Race condition demo, live priority inversion, data loading |
| `tools/` | Scheduling simulator CLI, Python generator |
| `docs/` | The documentation below |

## Documentation

| File | Read it to... |
| --- | --- |
| [docs/TUTORIAL.md](docs/TUTORIAL.md) | Build a feature step by step (start here) |
| [docs/TP.md](docs/TP.md) | Learn each layer with 7 small exercises (bus, tasks, semaphores, PIP/PCP, RM/EDF) |
| [docs/FRAMEWORK.md](docs/FRAMEWORK.md) | Look up the API and the coding patterns |
| [docs/DATA.md](docs/DATA.md) | Define data, load files, owner/replica rules |
| [docs/EVENTS.md](docs/EVENTS.md) | See every event and its payload |
| [docs/SCHEDULING.md](docs/SCHEDULING.md) | Use the simulator (RM, DM, EDF, LLF, servers, PIP/PCP) |
| [docs/AI.md](docs/AI.md) | The AI model (milestone 2) and AI-driven scheduling (milestone 6) |

## Several machines

Run `./build/broker 5000` on one machine, then start each node with that
machine's IP: `./build/decision_node 192.168.1.10 5000 60`. Open port 5000.

## Known limits (for the report)

- The broker is a single point of failure and sends with blocking `send()`.
- Cross-machine latency depends on clock synchronization (use NTP or round trips).
- The JSON reader handles flat payloads; CSV cells cannot contain commas.
- Sporadic queues hold 32 jobs; extra jobs are dropped (and counted).
- Linux SCHED_FIFO = fixed priorities: EDF/LLF between tasks and the aperiodic
  servers are studied in the simulator, not run live.
