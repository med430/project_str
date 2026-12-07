# Milestone 5 — Scheduling: RM, DM and EDF

## Objective

Milestone 5 studies the project's real-time tasks under Rate Monotonic (RM),
Deadline Monotonic (DM) and Earliest Deadline First (EDF). Each task set is
first analysed by hand (utilization, Liu & Layland bound, response-time
analysis, EDF test), then reproduced in the scheduling simulator
`build/schedsim` (see [SCHEDULING.md](SCHEDULING.md)), then loaded until a
deadline is missed. The hand computations are cross-checked by
`tools/sched_check.py`.

## Method

For a periodic task with execution time C, period T and relative deadline D:

| Test | Formula | Meaning |
|---|---|---|
| Utilization | U = Σ Ci / Ti | Fraction of the processor demanded. U > 1 can never be scheduled. |
| Liu & Layland (RM, D = T) | U ≤ n(2^(1/n) − 1) | Sufficient only: passing proves RM works, failing proves nothing. |
| Response time (fixed priority) | Ri = Ci + Σ ⌈Ri / Tj⌉ · Cj over higher-priority j | Iterate from Ri = Ci until stable; schedulable if Ri ≤ Di. |
| EDF (D = T) | U ≤ 1 | Necessary and sufficient. |

Priorities: RM = shortest period first; DM = shortest deadline first; EDF =
earliest absolute deadline first (changes at every job release).

The simulator names the tasks `events` (T1), `queues` (T2), `ai` (T3) and
`gates`. One tick is one millisecond.

## 1. The project example (`sched/examples/airport.txt`)

| Task | C (ms) | T = D (ms) | C / T |
|---|---:|---:|---:|
| `events` | 5 | 20 | 0.250 |
| `queues` | 10 | 50 | 0.200 |
| `ai` | 20 | 100 | 0.200 |

**Utilization.** U = 0.25 + 0.20 + 0.20 = 0.65. For n = 3 the bound is
3(2^(1/3) − 1) = 0.780. Since 0.65 ≤ 0.780, RM is schedulable; EDF is too
(0.65 ≤ 1).

**Response times under RM** (priority `events` > `queues` > `ai`):

- `events`: R = 5.
- `queues`: R = 10 + ⌈R/20⌉·5, so 10 → 15 → 15. R = 15.
- `ai`: R = 20 + ⌈R/20⌉·5 + ⌈R/50⌉·10, so 20 → 35 → 40 → 40. R = 40.

All three are below their deadlines (20, 50, 100 ms).

**Gantt chart over 100 ms by hand** (`#` running, `-` ready but waiting,
`.` idle):

```
t        0         10        20        30        40        50        60        70        80        90
events   #####...............#####...............#####...............#####...............#####...............
queues   -----##########...................................##########........................................
ai       ---------------#####-----###############............................................................
```

`events` runs at 0–5, 20–25, 40–45, 60–65 and 80–85; `queues` at 5–15 and
50–60; `ai` at 15–20 and 25–40 (preempted by `events` at 20, so it finishes at
40). The processor is busy 65 ms of 100 ms, which equals U.

RM, DM and EDF give the same schedule here: every deadline equals its period,
so DM = RM, and at each decision point the earliest deadline belongs to the
shortest-period task.

Simulator output (`.\str sched sched/examples/airport.txt --compare`):

```
== sched/examples/airport.txt | policy RM | protocol none | server none ==

t        0         10        20        30        40        50        60        70        80        90        
         |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    
events   #####...............#####...............#####...............#####...............#####...............
queues   -----##########...................................##########........................................
ai       ---------------#####-----###############............................................................

legend: # running   * running inside a critical section   - ready, waiting
        b blocked on a resource   . nothing to do

task        C    T    D    O   jobs  done   maxR misses
events      5   20   20    0      5     5      5      0
queues     10   50   50    0      2     2     15      0
ai         20  100  100    0      1     1     40      0

CPU busy 65/100 ticks, 9 context switches

== Schedulability tests ==
U = sum(C/T) = 0.650
Liu & Layland bound n(2^(1/n)-1) = 0.780 for n=3 -> U <= bound: schedulable under RM (sufficient test)
Response-time analysis (RM, protocol none):  R = C + B + sum(ceil(R/Tj)*Cj)
  events   B=0   R=5    D=20   ok
  queues   B=0   R=15   D=50   ok
  ai       B=0   R=40   D=100  ok
EDF / LLF (D = T): schedulable  <=>  U <= 1  ->  yes

== Comparison on the same task set (protocol none) ==
policy  misses  switches   events   queues       ai   <- max response time per task
RM           0         9        5       15       40
DM           0         9        5       15       40
EDF          0         9        5       15       40
LLF          0         9        5       15       40
```

The simulator agrees with the hand analysis: maximum responses 5, 15 and 40 ms,
no deadline miss, CPU busy 65/100.

## 2. When DM differs from RM (`sched/examples/airport_dm.txt`)

The same set plus a rare but urgent alert: `task alert C=2 T=100 D=5`.
U = 0.65 + 0.02 = 0.67.

**Prediction by hand, before running the simulator.** Under RM the alert has
the longest period, so it is ranked last and cannot run before `events`,
`queues` and `ai` have finished their jobs: it will miss D = 5. Under DM the
alert has the shortest deadline (5 < 20 < 50 < 100), so it runs first, finishes
at t = 2, and the other tasks are only delayed by 2 ms.

| Policy | Priority order | Response of `alert` | Deadline | Result |
|---|---|---:|---:|---|
| RM | `events` > `queues` > `ai` > `alert` (alert has the longest period) | 47 ms | 5 ms | **Miss** |
| DM | `alert` > `events` > `queues` > `ai` (alert has the shortest deadline) | 2 ms | 5 ms | Met |
| EDF | Earliest absolute deadline first: the alert's deadline (5) is the earliest at t = 0 | 2 ms | 5 ms | Met |

Under RM the alert is released at t = 0 but is ranked last because its period
is 100 ms; it only runs at 45–47 ms. Hand check: with the alert ranked last,
R = 2 + ⌈R/20⌉·5 + ⌈R/50⌉·10 + ⌈R/100⌉·20 converges to 47 > 5.

Under DM the alert runs first (0–2 ms) and delays the others slightly, but all
deadlines hold: `events` 7, `queues` 17, `ai` 47 ms.

**Conclusion.** RM and DM differ whenever D < T and the deadline order differs
from the period order. Here U is only 0.67, so the RM failure is a priority
assignment problem, not a load problem: the period is the wrong key for a rare
but urgent task.

Two notes on the simulator's printed tests for this set. Its response-time
line for the alert under RM (R = 37) is the first iteration that already
exceeds D = 5, where it stops; the converged value is 47, which the simulated
`maxR` column confirms. Its EDF line (Σ C/min(D,T) = 1.05) is only a
sufficient density test for D < T, so it is "inconclusive"; the simulation
itself shows no miss under EDF.

Simulator output (`.\str sched sched/examples/airport_dm.txt --compare`):

```
== /tmp/sb/airport_dm.txt | policy RM | protocol none | server none ==

t        0         10        20        30        40        50        60        70        80        90        
         |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    
events   #####...............#####...............#####...............#####...............#####...............
queues   -----##########...................................##########........................................
ai       ---------------#####-----###############............................................................
alert    ---------------------------------------------##.....................................................

legend: # running   * running inside a critical section   - ready, waiting
        b blocked on a resource   . nothing to do

task        C    T    D    O   jobs  done   maxR misses
events      5   20   20    0      5     5      5      0
queues     10   50   50    0      2     2     15      0
ai         20  100  100    0      1     1     40      0
alert       2  100    5    0      1     1     47      1

CPU busy 67/100 ticks, 10 context switches
DEADLINE MISS: alert, deadline t=5

== Schedulability tests ==
U = sum(C/T) = 0.670
Liu & Layland bound n(2^(1/n)-1) = 0.757 for n=4 -> U <= bound: schedulable under RM (sufficient test)
Response-time analysis (RM, protocol none):  R = C + B + sum(ceil(R/Tj)*Cj)
  events   B=0   R=5    D=20   ok
  queues   B=0   R=15   D=50   ok
  ai       B=0   R=47   D=100  ok
  alert    B=0   R=37   D=5    MISS
EDF / LLF (D < T): sum(C/min(D,T)) = 1.050 <= 1 is sufficient -> inconclusive

== Comparison on the same task set (protocol none) ==
policy  misses  switches   events   queues       ai    alert   <- max response time per task
RM           1        10        5       15       40       47
DM           0        11        7       17       47        2
EDF          0        11        7       17       47        2
LLF          0        11        7       17       47        2
```

## 3. Overload (`sched/examples/airport_overload.txt`)

The overload set adds `gates C=12 T=40` (gate allocation under several
simultaneous events). U = 0.25 + 0.20 + 0.20 + 0.30 = 0.95. For n = 4 the
bound is 4(2^(1/4) − 1) = 0.757. Since 0.95 > 0.757, the Liu & Layland test is
**inconclusive** and the response-time analysis has to decide.

RM priorities: `events` (20) > `gates` (40) > `queues` (50) > `ai` (100).

- `events`: R = 5.
- `gates`: R = 12 + ⌈R/20⌉·5, so 17 → 17. R = 17 ≤ 40.
- `queues`: R = 10 + ⌈R/20⌉·5 + ⌈R/40⌉·12, so 27 → 32 → 32. R = 32 ≤ 50.
- `ai`: R = 20 + ⌈R/20⌉·5 + ⌈R/40⌉·12 + ⌈R/50⌉·10, so 47 → 69 → 84 → 101 →
  116 → 116. R = 116 > 100: **deadline miss**.

**EDF test**: U = 0.95 ≤ 1, so EDF meets every deadline.

| Policy | Deadline misses | `events` | `queues` | `ai` | `gates` | Context switches |
|---|---:|---:|---:|---:|---:|---:|
| RM | 1 (`ai`) | 5 | 32 | **116** | 17 | 30 |
| DM | 1 (`ai`) | 5 | 32 | **116** | 17 | 30 |
| EDF | 0 | 10 | 34 | 74 | 25 | 27 |
| LLF | 0 | 10 | 37 | 88 | 29 | 50 |

(Maximum response time per task, in ms, over the 200 ms hyperperiod.)

EDF meets all deadlines but its price is visible: the short-period tasks
respond more slowly than under RM (`events` 5 → 10 ms, `gates` 17 → 25 ms)
because EDF no longer favours them by construction; it only guarantees that
no deadline is missed. DM equals RM because D = T. LLF also meets every
deadline but switches context far more often (50 against 27).

The simulator's response-time line for `ai` (R = 101) is, like the alert case,
the first iteration that exceeds D; the converged value is 116, matching the
simulated `maxR`. The prediction (RM misses on `ai`, EDF does not) is
confirmed by the run.

**Why EDF runs a task before another.** EDF ranks jobs by absolute deadline,
not by period. In the EDF run (`-p edf`) a new `events` job is released at
t = 80 with absolute deadline 100, while a `queues` job (released at t = 50,
deadline 100) is already running. The deadlines tie, the running job keeps the
processor, and `events` waits until t = 84 (under RM it would preempt
immediately). This is why `events` has a maximum response of 10 ms under EDF
against 5 ms under RM.

Simulator output (`.\str sched sched/examples/airport_overload.txt --compare`):

```
== sched/examples/airport_overload.txt | policy RM | protocol none | server none ==

t        0         10        20        30        40        50        60        70        80        90        
         |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    
events   #####...............#####...............#####...............#####...............#####...............
queues   -----------------###-----#######..................-------###-----#######............................
ai       --------------------------------########--------------------------------########-----------------###
gates    -----############.......................-----############.......................-----############...

t        100       110       120       130       140       150       160       170       180       190       
         |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    |    
events   #####...............#####...............#####...............#####...............#####...............
queues   -----##########...................................##########........................................
ai       ---------------#####-----------------###-----#####---------------------------###-----#####..........
gates    ....................-----############.......................-----############.......................

legend: # running   * running inside a critical section   - ready, waiting
        b blocked on a resource   . nothing to do

task        C    T    D    O   jobs  done   maxR misses
events      5   20   20    0     10    10      5      0
queues     10   50   50    0      4     4     32      0
ai         20  100  100    0      2     2    116      1
gates      12   40   40    0      5     5     17      0

CPU busy 190/200 ticks, 30 context switches
DEADLINE MISS: ai, deadline t=100

== Schedulability tests ==
U = sum(C/T) = 0.950
Liu & Layland bound n(2^(1/n)-1) = 0.757 for n=4 -> U > bound: inconclusive, see response times below
Response-time analysis (RM, protocol none):  R = C + B + sum(ceil(R/Tj)*Cj)
  events   B=0   R=5    D=20   ok
  queues   B=0   R=32   D=50   ok
  ai       B=0   R=101  D=100  MISS
  gates    B=0   R=17   D=40   ok
EDF / LLF (D = T): schedulable  <=>  U <= 1  ->  yes

== Comparison on the same task set (protocol none) ==
policy  misses  switches   events   queues       ai    gates   <- max response time per task
RM           1        30        5       32      116       17
DM           1        30        5       32      116       17
EDF          0        27       10       34       74       25
LLF          0        50       10       37       88       29
```

**What happens if the number of events doubles?** Adding a second copy of the
events task (`task events2 C=5 T=20`) gives U = 0.90, which is still
schedulable. Simulator results (CPU busy 90/100, no miss in any policy):

| Policy | `events` | `queues` | `ai` | `events2` |
|---|---:|---:|---:|---:|
| RM, DM | 5 | 20 | 80 | 10 |
| EDF | 5 | 30 | 60 | 10 |
| LLF | 9 | 30 | 79 | 10 |

The `ai` response doubles from 40 to 80 ms under RM, and the load leaves only
10 ms of slack (U = 0.90). Past U = 1 no policy can meet every deadline: the
backlog grows without bound.

## 4. Why EDF can use 100 % of the processor and RM cannot

RM fixes priorities by period, so a long-period task can be preempted
repeatedly by short-period ones at the worst moment; the guaranteed
utilization bound falls from 0.828 (n = 2) towards ln 2 = 0.693 as n grows.
EDF re-ranks the jobs by absolute deadline at every instant, so the processor
never runs a job whose deadline is later while a job with an earlier deadline
is waiting. For D = T this is optimal: the exact limit is U ≤ 1.

## Answers to the checklist questions

- **Why did this task run before that one under RM?** Fixed priority by
  period: `events` (20 ms) before `queues` (50 ms) before `ai` (100 ms). With the
  alert, RM still ranks it last (period 100 ms) although its deadline is 5 ms.
- **Under EDF?** By absolute deadline at each instant: the job whose deadline
  is earliest runs first (the alert at t = 0; see the tie example in section 3).
- **Which task is critical, and what is its deadline?** `events`, the critical
  event monitor, with D = 20 ms; in the DM study the alert, with D = 5 ms.
- **When do RM and DM give different results?** When D < T and the deadline
  order differs from the period order (the alert: T = 100 but D = 5).
- **Why can EDF use 100 % and RM not?** See section 4.
- **What happens if the number of events doubles?** Section 3: U goes from 0.65
  to 0.90, still schedulable; `ai` responds in 80 ms (RM) or 60 ms (EDF).
  Beyond U = 1 deadlines are missed under every policy.

## Running the study on Windows

With Docker Desktop running, open PowerShell in the project directory. The
simulator runs inside the image, so rebuild after adding or editing a file:

```powershell
.\str build
.\str sched sched/examples/airport.txt --compare
.\str sched sched/examples/airport_dm.txt --compare
.\str sched sched/examples/airport_overload.txt --compare
```

To check the hand computations (Python 3 on the host, or inside the image):

```powershell
python tools/sched_check.py all
.\str run python3 tools/sched_check.py all
```

## Limits

The analysis assumes independent periodic tasks, zero preemption cost, every
job running for its full C (worst case) and a simultaneous release at t = 0.
The simulator uses one tick per millisecond. The live system runs in Docker
without real-time priorities, so its measured timings differ from these ideal
results (see [MILESTONE3.md](MILESTONE3.md) and [SCHEDULING.md](SCHEDULING.md)).
