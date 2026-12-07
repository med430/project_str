# Smart Airport Real-Time System — Final Report

## Abstract

This project implements a distributed airport operations prototype. Independent
C and Python nodes exchange events through a TCP message broker. The system
tracks flights and gates, estimates the risk that passengers will miss a
connection, schedules real-time work, protects shared resources, and provides a
browser dashboard for live observation and demonstration.

The project combines a trained connection-risk model, POSIX-thread tasks,
semaphore/mutex-protected gate allocation, scheduling simulations, and
containerized integration tests. A normal scenario and a 16-flight burst were
run on Docker Desktop. The burst completed without recorded task deadline
misses or dropped jobs in either tested scheduling mode. However, the small
paired end-to-end timing sample did not show a consistent benefit from
SCHED_FIFO. These measurements are demonstrations on one host, not hard
real-time guarantees.

## 1. System overview

The system has separate processes for the flight node, decision node, AI node,
monitor, de-icing example, and dashboard. The broker routes newline-delimited
JSON messages over TCP. Each data table has one owner; other nodes maintain
replicas by applying update events or requesting a snapshot. The dashboard is
an observer and event injector, not part of the decision path.

The main operational path is:

1. An operator reports a flight delay.
2. The flight node updates the flight and its periodic monitor publishes a
   `FLIGHT_DELAY` event.
3. The decision node forwards the event to the AI node.
4. The AI node returns a connection-risk score and threshold.
5. A sporadic decision task selects `HOLD_CONNECTION` or `NO_HOLD`. If the
   assigned gate is down, it reserves an available replacement under the gate
   pool's synchronization protocol.
6. The decision and updated state are published for replicas and the dashboard.

The main task definitions and event formats are documented in
[`MILESTONE3.md`](./MILESTONE3.md) and [`EVENTS.md`](./EVENTS.md).

## 2. Results

### 2.1 Connection-risk model

The model is trained from July 2025 US DOT/BTS on-time flight data. Connections
are reconstructed from real flights; the target is whether the next flight
departs less than the assumed minimum connection time after the arriving flight
lands, or the arriving flight was diverted. The date-based split avoids
leakage between training and test days.

The retained gradient-boosting model achieved ROC-AUC 0.960, PR-AUC 0.832,
precision 0.75, recall 0.76, and F1 0.758 on the held-out test days. At similar
recall to the earlier formula, it produced 1,788 false alarms instead of
2,465. The operating threshold is selected on validation data rather than
assuming that a default probability threshold is calibrated for this model.
The model and dataset assumptions are detailed in [`AI.md`](./AI.md).

These are retrospective metrics on reconstructed US domestic connections.
Passenger-level missed-connection labels are not available in the source data,
and the 45-minute minimum connection time and local queue/gate penalties are
assumptions. The score is a risk estimate, not a guarantee.

### 2.2 Real-time tasks and resource synchronization

The live application uses periodic tasks for monitoring and sporadic tasks for
delay handling and decisions. The principal deadlines are 50 ms for
`T_forward`, 100 ms for `T_decide`, and 50 ms for `T_watchdog`. Observed maximum
execution times are measurements, not WCET proofs.

The resource demonstrations produced:

| Experiment | Result |
|---|---:|
| Unsynchronized concurrent gate allocation | 193 conflicts in 200 attempts |
| Semaphore + mutex synchronized allocation | 0 conflicts in 200 attempts |
| High-priority waiter H without an inheritance/ceiling protocol | 81.8 ms wait |
| H with PIP | 23.3 ms wait |
| H with PCP | 23.3 ms wait |

The race experiment illustrates why the gate pool needs both a count of free
gates and a protected state transition. The priority-inversion experiment
shows how PIP/PCP limits the delay caused by a lower-priority lock holder. These
are finite demonstrations, not exhaustive proofs.

### 2.3 Scheduling analysis and AI-driven ordering

For `sched/examples/airport.txt`, utilization is 0.650 and the Liu–Layland
bound for three periodic tasks is approximately 0.780. RM, DM, EDF, and LLF
completed the simulator run with no deadline misses; RM response-time analysis
gave 5, 15, and 40 ms for the three tasks.

For `sched/examples/airport_overload.txt`, utilization is 0.950, above the RM
bound of approximately 0.757. This bound alone is inconclusive. The finite
simulator run reported one miss under RM and DM and zero under EDF and LLF;
response-time analysis predicts 101 ms for the AI task against a 100 ms
deadline. This illustrates that scheduler choice and workload matter, and
that a simulation result is not a general schedulability proof.

The separate AI-scheduling experiment uses 30 held-out real connections and
compares arrival-order service with risk-first service. Each simulated
decision has 5 ms execution cost and a 100 ms deadline:

| Load | Ordering | Truly missed connections: average / max response | Their deadline misses |
|---|---|---:|---:|
| Normal, 12 jobs | Fixed arrival order | 50.7 / 64.4 ms | 0 of 4 |
| Normal, 12 jobs | AI risk first | 17.0 / 24.5 ms | 0 of 4 |
| Overload, 30 jobs | Fixed arrival order | 97.7 / 154.6 ms | 6 of 11 |
| Overload, 30 jobs | AI risk first | 41.7 / 114.5 ms | 1 of 11 |

Risk-first ordering changes *which* jobs are served early; it does not create
capacity or guarantee every deadline under overload. In the overloaded
experiment, one genuinely missed connection was still prioritized too low by
the model.

### 2.4 Broker message latency

A local single-host test sent 100 messages at each configured offered rate.
The measurements include the local Docker broker path and should be treated as
one-run observations:

| Offered rate | Average latency | Maximum latency |
|---:|---:|---:|
| 10 messages/s | 3.161 ms | 9.802 ms |
| 100 messages/s | 3.457 ms | 41.013 ms |
| 1,000 messages/s | 2.408 ms | 9.095 ms |
| 10,000 messages/s | 12.397 ms | 14.843 ms |

The non-monotonic averages and the 41 ms maximum at 100 messages/s underline
the effects of small sample size, container scheduling, and host load. These
figures are not throughput guarantees.

### 2.5 Integration, dashboard, and burst test

The browser dashboard at `http://localhost:8080` shows the 18-flight dataset,
gate state, security queue, recent decisions, and event-to-decision latency.
Its controls can publish delay, gate-down, and queue-update events. The default
scenario uses a queue update, marks G12 down, then delays TU701; the decision
reserves G15 and issues a connection decision.

For the burst test, `data/scenario_overload.jsonl` sends 16 flight-delay events
at the same scheduled time, after a queue update and a G12 failure. Each run
produced all 16 decisions. The decision task recorded zero misses and zero
dropped jobs in both modes. The measured event-to-decision results were:

| Run | Samples | Average | Median | Minimum–maximum |
|---|---:|---:|---:|---:|
| Normal scenario, SCHED_OTHER | 3 | 78.62 ms | 84.70 ms | 65.39–85.76 ms |
| Normal scenario, SCHED_FIFO | 3 | 51.26 ms | 57.26 ms | 37.89–58.64 ms |
| 16-event burst, SCHED_OTHER | 16 | 12.57 ms | 10.91 ms | 10.58–16.87 ms |
| 16-event burst, SCHED_FIFO | 16 | 37.03 ms | 36.53 ms | 34.30–40.79 ms |

The Compose configuration grants `SYS_NICE` to the node containers. With that
capability, the task threads were created with SCHED_FIFO and the runtime did
not log its SCHED_OTHER fallback. Without it, the fallback was explicitly
logged. The normal scenario was faster in the single SCHED_FIFO sample, while
the 16-event burst was slower end to end; therefore these results do **not**
establish that SCHED_FIFO consistently improves application latency. The
decision-task execution/response measurements remained below their configured
deadlines in both burst runs, but end-to-end time also includes the broker,
Python AI process, periodic detection, and container/host scheduling.

The burst is a finite integration test, not a sustained CPU-overload test. It
matches the decision node's 16-entry pending-AI limit; bursts larger than this
were not validated. The measured end-to-end time also must not be confused
with the 100 ms deadline of the `T_decide` job: that job's deadline begins when
the AI result triggers it, while event-to-decision time includes earlier
pipeline stages.

## 3. Limitations

- Docker Desktop/WSL and a single Windows host are not a hard real-time
  deployment environment. Results depend on host and container scheduling.
- The broker is a single point of failure and uses blocking sends.
- The AI is probabilistic. Its US domestic training data, reconstructed labels,
  assumed connection-time threshold, and locally estimated penalties do not
  capture all airport operations.
- Sporadic task queues are finite. The decision node tracks at most 16 pending
  AI requests; overload beyond the tested burst needs explicit validation.
- The burst and broker measurements were single runs with small samples. Repeat
  trials under controlled CPU load and with a larger workload before drawing
  statistical or deployment conclusions.
- EDF/LLF comparisons are simulator results; the live POSIX tasks use fixed
  priorities when SCHED_FIFO is available.

## 4. Reproducing the demonstration

From PowerShell in the repository directory, with Docker Desktop running:

```powershell
docker compose up --build -d
docker compose ps
```

Open `http://localhost:8080` in a browser. In a second PowerShell window, play
the standard scenario:

```powershell
docker compose run --rm inject data/scenario.jsonl
```

For a fresh high-load demonstration, restart the stack to clear its in-memory
gate state, then play the burst:

```powershell
docker compose down
docker compose up -d
docker compose run --rm inject data/scenario_overload.jsonl
```

View live decision logs with `docker compose logs -f decision`. Stop the system
with `docker compose stop`; the C nodes print their task statistics during
shutdown. Run the focused dashboard tests with:

```powershell
python -m unittest discover -s tests
node --check web/app.js
docker compose config --quiet
```

## 5. Presentation-day plan

### Suggested 5–7 minute walkthrough

1. **Introduce the architecture (about 1 minute).** Show the independent
   flight, decision, AI, monitor, and broker processes. Explain that events go
   through the broker and that the dashboard observes the system without being
   in the decision path.
2. **Open the dashboard (about 30 seconds).** Point out the flights, gates,
   queue, decision history, and latency display.
3. **Run the standard scenario (about 1 minute).** Use the second-terminal
   command above. Show queue = 120, G12 changing to DOWN, and TU701 being moved
   to G15 with a `HOLD_CONNECTION` decision. Explain that the gate must be
   marked down before the delay arrives for the reassignment to occur.
4. **Explain the timing and task model (about 1 minute).** Point out that
   `T_forward`, `T_decide`, and the periodic monitors have configured deadlines.
   The observed event-to-decision time includes multiple pipeline stages and is
   a measurement, not a hard guarantee.
5. **Present the results (about 1–2 minutes).** Use the report tables to show
   the synchronization race results, PIP/PCP wait reduction, RM/DM/EDF/LLF
   simulation, and the AI risk-first comparison.
6. **Be candid about limitations (about 30 seconds).** State that this is a
   single-host Docker demonstration, that the AI score can be wrong, and that
   the small SCHED_OTHER/SCHED_FIFO comparison was inconsistent under burst
   load.

### Short explanation to rehearse

> “A delay event is detected by the flight node, routed through the broker,
> scored by the AI, and handled by a sporadic decision task. If the assigned
> gate is unavailable, the synchronized gate pool reserves another one. The
> dashboard lets us observe the same events live. The scheduler and AI improve
> responsiveness and ordering, but the measured Docker timings are experimental
> results—not hard real-time guarantees.”

If the instructor asks why the real-time comparison is not uniformly faster,
explain that SCHED_FIFO only affects eligible task threads. The broker, Python
AI, host virtualization, and event detection remain in the measured path; the
small test is insufficient to isolate their effects.
