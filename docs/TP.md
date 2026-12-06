# TPs — learn the framework by breaking it

Seven small exercises, one layer at a time. Each one is 30–60 lines of code.
There are **no solutions here on purpose**: write the code, run it, and answer
the questions in your own words. Those questions are the ones you will be
asked at the defense.

Do them in order. Read [TUTORIAL.md](TUTORIAL.md) first.

## Before you start

You need Linux or WSL (Ubuntu) with `gcc`, `make` and `python3`.

```bash
make                       # builds build/librtair.a and the tools
mkdir -p tp                # put your TP code here
```

Compile a C exercise against the framework:

```bash
gcc -Wall -O2 -Iinclude -pthread tp/tp2.c build/librtair.a -o build/tp2 -lm
```

Exercises that use the bus need a broker running in another terminal:

```bash
./build/broker 5000
```

Keep the broker's terminal visible: its log is the timeline of everything
that happens.

---

## TP1 — Ping-pong (the bus)

**Build.** Two Python nodes.
- `ping.py`: every second, publishes `PING` with `{"sent": <time in µs>}`.
- `pong.py`: subscribes to `PING` and answers `PONG` **to the sender only**,
  copying the payload.
- `ping.py` subscribes to `PONG` and prints the round-trip time.

**Hints.**
- Start from `python/examples/monitor.py` (how to import `rtbus`).
- `Node.run(seconds=1)` returns after one second: a loop of
  `publish` + `run(seconds=1)` sends one ping per second and still receives.
- `msg["origin"]` is the sender's name. `rtbus.now_us()` gives the time.

**Observe.** Watch the broker log while it runs. Then start a third node
subscribed to `"*"`.

**Questions.**
1. Does the `"*"` node see the `PONG`s? Why, given that they are sent to one node? (look at `broker.c`)
2. Why is round-trip time more reliable than `now - msg["ts"]` across two machines?
3. What happens to `ping.py` if you stop the broker? If you restart it?

---

## TP2 — A periodic task (period, deadline, overrun)

**Build.** A C program (no bus needed) with one periodic task:
T = 100 ms, D = 100 ms, C = 1 ms. Its function only calls `rt_log`.
Run it 3 seconds, then `rt_task_stop_all()` and `rt_task_print_stats()`.

**Hints.** Copy the `rt_task_create(&(rt_task_cfg_t){ ... })` pattern from
[FRAMEWORK.md](FRAMEWORK.md). Call `rt_log_init("tp2")` first.

**Then break it.** Add `usleep(150000)` (150 ms) inside the task function.

**Questions.**
1. Before the change: how many jobs, what is the max response time, how many misses?
2. After: why does the response time **keep growing** from job to job instead of staying at 150 ms? (look at `periodic_main` in `src/rt_task.c`: how is the next release time computed?)
3. Why `clock_nanosleep` with `TIMER_ABSTIME` and not `usleep(period)`? What would drift?
4. Find the line where a deadline miss is detected. What exactly is compared?

---

## TP3 — A sporadic task (events, queue, overload)

**Build.** A C node connected to the broker. A sporadic task `T_work`
(D = 50 ms) that does `usleep(20000)` and logs the event's payload.
The handler for the event `WORK` is **one line**: `rt_task_trigger(g_t, m)`.

Send it 50 events at the same instant: write `tp/burst.jsonl` with 50 lines
`{"at_ms": 0, "type": "WORK", "payload": {"n": 1}}` (change `n`), then
`python3 python/inject.py tp/burst.jsonl`.

**Questions.**
1. **Predict first**, then check: how many jobs run, how many are `dropped`? (the queue size is in `src/rt_task.c`)
2. Which jobs miss their deadline, and why the later ones more than the first ones?
3. Change to `.queue = RT_QUEUE_EDF` and trigger with `rt_task_trigger_ex(t, m, deadline, 0)` using a different deadline per event (read it from the payload). What changes in the execution order?
4. What is the difference between a sporadic and an aperiodic task? Which one is this?

---

## TP4 — The bad handler

**Build.** Take TP3, but move the `usleep(20000)` **into the handler** and
call the work directly there (no task). Subscribe to a second event `PING`
too, and log when each `PING` arrives.

Send the 50 `WORK` events, then one `PING` right after.

**Questions.**
1. How late is the `PING` logged? Explain with `rx_main` in `src/rt_bus.c`.
2. Why does nothing get `dropped` now, and why is that **worse**, not better?
3. State the rule "handlers are one line" and justify it in two sentences.

---

## TP5 — Five buses (counting semaphore + mutex)

This is the PDF's second example for milestone 4.

**Build.** A C program (no bus). A pool of 5 buses `BUS1`..`BUS5`.
8 threads (`pthread_create`, not tasks) start together (use a
`pthread_barrier_t`), each takes a bus with `rt_pool_acquire(..., 500)`,
keeps it 100 ms, logs it, then `rt_pool_release`.

Run it twice: `rt_pool_create("buses", ids, 5, 1)` then with `0`.

**Questions.**
1. Synchronized: which threads wait, how long, and which line makes them wait? (`src/rt_resource.c`)
2. Unsynchronized: count the times two threads got the same bus. Where is the "window" that allows it?
3. Why does the pool need **both** a semaphore and a mutex? What goes wrong with only the semaphore? Only the mutex?
4. Change the timeout to 50 ms. What do the last 3 threads get, and what should a real-time task do then?

Compare your code with `tests/race_demo.c` afterwards.

---

## TP6 — Priority inversion (PIP / PCP)

**Run.** `sudo ./build/inversion_live` (SCHED_FIFO needs root). Then read
`tests/inversion_live.c` (about 100 lines) and `src/rt_sync.c` (20 lines).

**Questions.**
1. Draw the timeline of L, M and H **without** a protocol. When does H get the mutex?
2. Same with PIP. Who runs at which priority between 5 ms and 30 ms?
3. What is the difference between PIP and PCP? What does the ceiling value mean?
4. Why does the test pin every thread to CPU 0? What would you see on 4 cores?
5. Which mutex in `nodes/decision_node.c` uses PIP, and which two tasks could cause an inversion on it?

Write down **your own** measured times: these are numbers for the report.

---

## TP7 — Scheduling by hand, then with the simulator

The PDF's example: T1 C=5 T=20, T2 C=10 T=50, T3 C=20 T=100 (1 tick = 1 ms).

**By hand first.**
1. Compute U. Compare it with the Liu & Layland bound for 3 tasks.
2. Response-time analysis for each task: `R = C + Σ ceil(R/Tj)·Cj` over the higher-priority tasks. Iterate until R stops changing.
3. Draw the RM Gantt chart over the hyperperiod (100 ms).

**Then check.**

```bash
./build/schedsim sched/examples/airport.txt -p rm
./build/schedsim sched/examples/airport.txt --compare
./build/schedsim sched/examples/airport_overload.txt --compare
```

**Questions.**
1. Does your Gantt chart match the simulator's? If not, who is wrong?
2. Why are RM and DM identical on this task set? Write a task set where they differ.
3. In the overload file, which task misses under RM, and why does EDF not miss? What is EDF's test?
4. Why can't the framework run EDF between threads live? (see [SCHEDULING.md](SCHEDULING.md))

---

## When you are done

You should be able to answer, without notes:
- Which POSIX call is behind `rt_task_create`, `rt_pool_acquire`, `rt_mutex_init`, `rt_bus_publish`?
- What does the framework measure for each job, and how?
- What happens, step by step, when `DELAY_REPORTED` for TU701 arrives? (run `./run_demo.sh` and follow the logs)
