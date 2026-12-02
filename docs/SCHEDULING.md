# Scheduling — simulator and live

## Simulator: `./build/schedsim`

```bash
./build/schedsim FILE [-p POLICY] [-r PROTOCOL] [-s SERVER] [-q QUANTUM] [-H HORIZON]
                      [--csv out.csv] [--compare]
```

| Option | Values |
| --- | --- |
| `-p` | `rm` (default), `dm`, `fp` (your priorities, 1 = highest), `edf`, `llf`, `fifo`, `sjf`, `rr` |
| `-r` | `none` (default), `pip`, `pcp` |
| `-s` | `none`, `background`, `polling`, `deferrable`, `sporadic` (servers need rm/dm/fp) |
| `-q` | Round-Robin quantum (default 2) |
| `-H` | Horizon in ticks (default: hyperperiod, longer if there are aperiodic tasks) |
| `--compare` | RM, DM, EDF, LLF side by side: misses, context switches, max response times |
| `--csv` | Writes the schedule (one row per tick) for a chart in the report |

Output: Gantt chart (`#` running, `*` in a critical section, `-` waiting,
`b` blocked on a resource), statistics per task, and the tests: U, Liu & Layland
bound, response-time analysis with blocking `R = C + B + Σ ceil(R/Tj)·Cj`, EDF test.

### Task-set file

```
task      NAME C=6 T=20 [D=20] [O=0] [P=3]
aperiodic NAME C=3 at=7
cs        TASK RESOURCE start=1 len=2     # locks after 1 tick of execution, for 2 ticks
server    polling T=8 C=2 P=1
```

### Examples (`sched/examples/`)

| File | Shows |
| --- | --- |
| `airport.txt`, `airport_overload.txt` | The project's tasks; under load RM misses, EDF does not |
| `rm_vs_edf.txt` | U = 0.971: RM misses, EDF/LLF schedule it |
| `course_servers.txt` | Chapter 7, slides 18–27: the 4 aperiodic servers |
| `inversion.txt` | Priority inversion, fixed by PIP / PCP |
| `deadlock.txt` | PIP deadlocks on nested locks, PCP does not |

Checked against the course: background 17/35, polling 17/33, deferrable 10/26,
sporadic 16/32 (the slide's table says 17 for e1, its chart shows 16).

## Live, in the framework

| Feature | Call |
| --- | --- |
| RM / DM priorities | `rt_task_apply_policy(RT_PRIO_RM)` / `RT_PRIO_DM` after creating tasks |
| EDF between jobs of a task | `.queue = RT_QUEUE_EDF` + `rt_task_trigger_ex(t, m, deadline_ms, 0)` |
| AI-driven order (milestone 6) | `.queue = RT_QUEUE_URGENCY` + `rt_task_trigger_ex(t, m, 0, risk)` |
| PIP / PCP mutex | `rt_mutex_init(&m, RT_PROTO_PIP, 0)`, `rt_pool_set_protocol(pool, RT_PROTO_PCP, ceiling)` |
| Demo | `sudo ./build/inversion_live`: H waits 85 ms without protocol, 25 ms with PIP/PCP |

Linux SCHED_FIFO is preemptive fixed-priority scheduling, so RM and DM run live.
EDF/LLF between tasks and the aperiodic servers are studied in the simulator.
Live PCP uses POSIX `PTHREAD_PRIO_PROTECT` (immediate-ceiling variant: same
guarantees, simpler); the simulator implements the course's original PCP.
