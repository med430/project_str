# AI Smart Airport — what is left

The remaining work, split into 3 parts. Pick one, put your name on it, and follow the checklist.

> **Breathe:** the system already works. The framework, the airport nodes, the AI model and the Docker setup run end to end: a delayed flight goes through the flight node, the AI, the decision node and comes back with a gate and a decision. **Nobody has to write the system.** What is left is mostly running things, measuring, explaining and writing. Each part below is about 6–7 hours, with a step-by-step checklist and the exact commands.

## Already done

| Milestone | What exists |
|---|---|
| M1 Scope | Problem, entities, events, architecture, a simulated scenario |
| M2 + M6 AI | Real model trained on US flight data, used by the decision node; AI-ordered scheduling measured (`docs/AI.md`) |
| M3 Threads | Periodic and sporadic tasks on POSIX threads, measured (`docs/MILESTONE3.md`) |
| Framework + M7 | Tasks, semaphores, PIP/PCP, message bus, broker, shared tables, scheduling simulator, Docker |

## The 3 parts

| Part | Milestones | In short | Time |
|---|---|---|---:|
| **Part A** | M4 Synchronization + M7 measurements | Show the gate race and its fix, priority inversion, list the shared resources; measure message latency under load and on 2 PCs | ≈6h |
| **Part B** | M5 RM / DM / EDF | The scheduling study: analysis by hand, then the simulator, then overload. The most "course" part | ≈7h |
| **Part C** | M8 Integration + report editor | Rehearse the professor's demo, overload on the real system, measurements; assemble the final report | ≈7h |

One small piece of code (a message-load test for Part A) is written by the framework author, so Part A only runs it.

## Rules that make it easy

- Start with the setup below, then go straight to your part. If you want to practise first, `docs/TP.md` has short optional exercises for each part.
- AI help is fine for drafting and explaining. But check every number by running it or computing it, and only hand in what you can explain. At the defense, each person answers on their part.
- Stuck for more than 30 minutes? Ask in the group. The framework author knows every file.
- Save every output (copy the terminal text into a file). The report needs the real numbers.

## Setup (everyone, 15 minutes)

1. Get the latest code: `git pull`
2. Start Docker Desktop and wait for “Engine running”.
3. In PowerShell, in the project folder:

```powershell
.\str build           # build the image (again after any code change)
.\str demo            # you should see: TU701 -> HOLD_CONNECTION, gate G15
.\str                 # lists every command
```

Then read `README.md` (10 minutes).

---

# Part A — Synchronization (M4) + messages (M7)

**≈6h**

**What already exists:** `tests/race_demo.c` is the PDF's own example (G15/G18, TU701 and TU702 at the same instant), run without then with synchronization. `src/rt_resource.c`: the gate pool (counting semaphore + mutex, timeout, gate DOWN). PIP/PCP and `tests/inversion_live.c`. The message bus already timestamps every message.

## Step 1 — Get familiar (≈ 1 h)

- Read `include/rt_resource.h`, then the gate part of `nodes/decision_node.c`. Optional practice: TP5 and TP6 in `docs/TP.md`.

## Step 2 — Show the problem and the fix (≈ 1 h)

- Run `.\str race`. Note how many conflicts happen without synchronization, and that there are none with it.
- Run `.\str inversion`. Note how long H waits with no protocol, with PIP and with PCP.
- Optional (the PDF suggests it): a second example with a counting semaphore for 5 buses (TP5 shows how).

## Step 3 — Shared resources of our airport (≈ 30 min)

Make a table: resource (gates, de-icing pads, the flight table, the security queue counter…) → which threads use it → which mechanism protects it → why that one.

## Step 4 — Communication measurements (≈ 2 h)

- Run the message-load test (provided by the framework author) at increasing rates, e.g. 10, 100, 1 000, 10 000 messages per second. Record the average and maximum latency at each rate.
- Distributed test: run `.\str up` on PC 1. On PC 2 (same Wi-Fi), send events to PC 1's IP:

```powershell
.\str run python3 python/inject.py --host IP_OF_PC1 --delay TU701 25
```

Compare the latencies printed by the monitor on PC 1 with the single-PC run. Allow port 5000 in PC 1's firewall if it doesn't connect.

## Step 5 — Write (≈ 1.5 h)

- M4 section (2–3 pages): the problem, the race shown, the fix, priority inversion and PIP/PCP, your resource table.
- M7 section (1–2 pages): message format (id, type, origin, timestamp), how nodes stay consistent (owner/replica), your latency table and what happens when messages increase.

## Done when you can answer, without notes

- Which resource does the semaphore protect? What does the mutex protect that the semaphore doesn't?
- What went wrong without synchronization, exactly?
- What is priority inversion, and how do PIP and PCP fix it?
- Why is there a timeout on the gate request?
- What is in a message? What is the communication time? What happens when messages double?

---

# Part B — Scheduling: RM, DM, EDF (M5)

**≈7h**

**What already exists:** the simulator `schedsim` (RM, DM, EDF, LLF, Gantt chart, utilization, Liu & Layland test, response-time analysis). `sched/examples/airport.txt` is the PDF's exact task set. `airport_overload.txt` adds load. Guide: `docs/SCHEDULING.md`.

## Step 1 — Get familiar (≈ 1 h)

- Revise from the course: utilization U, the Liu & Layland bound, response-time analysis, EDF's test U ≤ 1. Read `docs/SCHEDULING.md`. Optional practice: TP7 in `docs/TP.md`.

## Step 2 — The PDF's example, by hand then in the program (≈ 2 h)

| Task | C (ms) | T = D (ms) |
|---|---:|---:|
| T1 events | 5 | 20 |
| T2 passenger queues | 10 | 50 |
| T3 AI analysis | 20 | 100 |

- By hand: compute U and compare it with the Liu & Layland bound for 3 tasks.
- By hand: response time of each task under RM. Draw the Gantt chart over 100 ms.
- Then run `.\str sched sched/examples/airport.txt --compare` and check that it matches your work.

## Step 3 — When DM differs from RM (≈ 1 h)

In `airport.txt` every deadline equals its period, so DM gives the same result as RM. Create `sched/examples/airport_dm.txt`: copy `airport.txt` and add a rare but urgent alert:

```text
task alert C=2 T=100 D=5
```

Predict by hand what RM and DM do with the alert. Then run it with `--compare` and explain the result.

## Step 4 — Overload (≈ 1 h)

- `airport_overload.txt` adds gates `C=12 T=40`. Compute U by hand. Can the Liu & Layland test decide?
- Do the response-time analysis of the lowest-priority task under RM. Does it meet its deadline? What does EDF's test say?
- Run it with `--compare` and compare with your prediction.

## Step 5 — Write (≈ 2 h)

M5 section: your hand analysis, the simulator outputs (Gantt charts, tables), RM vs DM vs EDF, what happens under load. Copy the Gantt charts and tables from the terminal, and redraw them neatly if you want.

## Done when you can answer, without notes

- Why did this task run before that one, under RM? under EDF?
- Which task is critical, and what is its deadline?
- When do RM and DM give different results?
- Why can EDF use the processor up to 100 % and RM not?
- What happens if the number of events doubles?

---

# Part C — Integration and final demo (M8) + report editor

**≈7h**

**What already exists:** `.\str up` starts one container per node (broker, flight, decision, AI, de-icing, monitor). `.\str inject` sends events into it. Each decision prints its event→decision time.

## Step 1 — Get familiar (≈ 30 min)

Read `docs/EVENTS.md`. Optional practice: TP1 and TP3 in `docs/TP.md`.

## Step 2 — Rehearse the professor's demo (≈ 1 h)

Window 1: `.\str up` — Window 2, one at a time:

```powershell
.\str inject --delay TU701 25
.\str inject --gate-down G12
.\str inject --queue 150
```

- Write down what each node does, the decision, the gate chosen and the event→decision time.
- Understand why event→decision is about 70–90 ms (hint: the period of `flight_monitor`).
- When done: Ctrl+C in window 1 (each node prints its task statistics), then `.\str down`.

## Step 3 — Overload on the real system (≈ 1.5 h)

Add more flights to `data/flights.csv` (there are only 3), then a scenario file with many delays at once, modelled on `data/scenario.jsonl`. Data only, no code.

Run it with `.\str build` then `.\str up` + `.\str inject data/your_file.jsonl`. Compare response times and deadline misses with the normal scenario.

## Step 4 — Measurements with real-time priorities (≈ 30 min)

So far everything ran without real-time priorities (the log says `SCHED_OTHER`). Add `cap_add: [SYS_NICE]` to the nodes in `docker-compose.yml`, rebuild, rerun Steps 2 and 3. Keep both sets of numbers.

## Step 5 — Assemble the report (≈ 3.5 h)

| Section | Source |
|---|---|
| Architecture, scenario (M1) | `README.md` + M1 work |
| AI model (M2), AI scheduling (M6) | `docs/AI.md` |
| Task model (M3) | `docs/MILESTONE3.md`, `docs/FRAMEWORK.md` |
| Synchronization (M4), communication (M7) | Part A |
| RM / DM / EDF (M5) | Part B |
| Integration, overload, measurements (M8) | Your Steps 2–4 |
| Limits | You (below) |

- One style, one set of numbers (all from the same runs).
- Limits section: runs without real-time priorities, timing jitter in Docker/WSL, the AI is probabilistic (no guarantee), assumptions in the data.

## Done when you can answer, without notes

- Which task was critical in the demo, and what was its deadline?
- What was the response time from the delay to the decision, and where does it come from?
- What happens when many delays arrive at once?

---

# Together: the defense

From the PDF, the professor triggers a 25-minute delay on TU701, makes G12 unavailable and raises the security queue to 150, then asks questions. Everyone should be able to answer these, not only the owner of each part.

| Question | Who answers first | Where to find it |
|---|---|---|
| Which task was critical? What was its deadline? | Part C | `docs/MILESTONE3.md`, demo logs |
| Why was this task executed before another? | Part B | M5 section |
| Which resource was protected by the semaphore? | Part A | M4 section |
| What was the response time? | Part C | Demo logs, M8 section |
| What happens if the number of events doubles? | B (theory), C (system), A (messages) | Overload results |
| How does the AI influence the decision? Is that a guarantee? | M2/M6 owner | `docs/AI.md` |

## Suggested order

| Phase | Everyone |
|---:|---|
| 1 | Setup, then Step 1 of your part. Ask questions early. |
| 2 | Run, measure, analyse (Steps 2–4 of your part). Share your numbers in the group. |
| 3 | Write your section. Part C starts assembling as sections arrive. |
| 4 | Mock defense: each person asks the others the questions above. |

> **If you feel lost:** run `.\str demo` and read its output line by line with `README.md` open. Every line is a piece of the project you can explain. Then come back to your checklist: one box at a time.
