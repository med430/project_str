# Milestone 3 — Real-Time Task Modeling and POSIX Threads

## Objective

Milestone 3 models important airport functions as concurrent tasks, assigns
each task a role and timing parameters, and measures execution and response
times. The implementation uses the POSIX-thread task abstraction in
`src/rt_task.c`.

## Task model

| Task | Kind | Period / minimum inter-arrival | Deadline | WCET estimate | Criticality | Responsibility |
|---|---|---:|---:|---:|---|---|
| `flight_monitor` | Periodic | 100 ms | 100 ms | 1 ms | High | Checks reported flight delays and publishes `FLIGHT_DELAY`. |
| `queue_monitor` | Periodic | 500 ms | 500 ms | 1 ms | Medium | Samples the latest security queue size and estimates waiting time. |
| `T_forward` | Sporadic | Event-triggered | 50 ms | 1 ms | High | Forwards a flight-delay event to the AI node. |
| `T_decide` | Sporadic | Event-triggered | 100 ms | 5 ms | High | Processes the AI result and produces the flight decision. |
| `T_watchdog` | Periodic | 50 ms | 50 ms | 1 ms | High | Detects overdue AI requests and runs the fallback decision. |
| `T_snapshot` | Periodic | 1,000 ms | 1,000 ms | 1 ms | Low | Publishes the current gate state for monitoring. |

For sporadic tasks, `period_ms = 0` means that no minimum inter-arrival time is
specified. Their relative deadlines still apply to each triggered job.

The WCET values in the table are estimates supplied when each task is created.
The framework's `maxC(ms)` column reports the greatest execution time observed
during a run; it is not a proof of WCET.

## Execution flow

1. The flight node receives a `DELAY_REPORTED` event and records the updated
   flight.
2. `flight_monitor` periodically checks pending flight reports and publishes
   `FLIGHT_DELAY`.
3. That event triggers `T_forward`, which sends an `AI_REQUEST` to the AI node.
4. The Python AI node predicts the connection risk and returns `AI_RISK`.
5. `AI_RISK` triggers `T_decide`, which produces a decision. Separately,
   `queue_monitor` continues sampling the queue every 500 ms.

The C task abstraction creates one POSIX thread for each task. Periodic tasks
use absolute `CLOCK_MONOTONIC` release times; sporadic tasks wait for events in
a condition-variable-backed queue. Tasks execute concurrently, while the
framework records response time, execution time, deadline misses, and dropped
jobs.

The AI request-forwarding task is measured by the C framework. Model inference
itself runs in the separate Python AI node and reports its own `infer_ms`
measurement.

## Running the demonstration on Windows

With Docker Desktop running, open PowerShell in the project directory:

```powershell
docker build -t project-str .
docker run --rm project-str
```

The scenario sends queue, gate, and flight-delay events. During the run, show
the interleaved periodic queue/flight logs, event-triggered AI and decision
logs, and the task statistics printed when the nodes finish. The statistics
include job count, average and maximum response time, maximum execution time,
deadline misses, and dropped jobs.

## Sample measurement

One containerized run produced the following task statistics. These are
example measurements from that run, not guaranteed values; timings vary with
the host and system load.

| Task | Jobs | Average response | Maximum response | Maximum execution | Deadline misses | Dropped |
|---|---:|---:|---:|---:|---:|---:|
| `flight_monitor` | 41 | 0.236 ms | 0.508 ms | 0.115 ms | 0 | 0 |
| `queue_monitor` | 8 | 0.267 ms | 0.407 ms | 0.056 ms | 0 | 0 |
| `T_forward` | 3 | 0.064 ms | 0.096 ms | 0.038 ms | 0 | 0 |
| `T_decide` | 3 | 0.519 ms | 1.381 ms | 1.346 ms | 0 | 0 |

For the same run, the AI node reported an inference time of 0.128 ms for TU701,
and the decision node reported an event-to-decision time of 74.43 ms.

## Scheduling note

The container reported that it lacked real-time privileges and therefore used
`SCHED_OTHER`. The tasks are concurrent POSIX threads and their deadlines are
measured, but this run does not demonstrate hard real-time scheduling
guarantees. The logged `miss` count only indicates whether jobs completed
within their configured deadlines in this experiment.

## Implementation

- `src/rt_task.c` creates and manages periodic and sporadic task threads,
  measures each job, and prints task statistics.
- `nodes/flight_node.c` defines `flight_monitor` and `queue_monitor`.
- `nodes/decision_node.c` defines `T_forward`, `T_decide`, `T_watchdog`, and
  `T_snapshot`.
