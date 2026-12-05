# AI — connection-risk model (milestone 2) and AI-driven scheduling (milestone 6)

## Milestone 2 — a model trained on REAL flights

**Question:** when a delayed flight takes off towards our hub, will its
connecting passengers miss their next flight?
**Output:** `risk` in [0, 1] + `threshold`, sent back in `AI_RISK`.
`decision_node` holds the connection when `risk >= threshold`.

### Data: real US flights, connections rebuilt

No public dataset says which passenger missed which connection (that is airline
data). So we rebuild connections from **BTS On-Time Performance** (US DOT,
public domain, one row per real flight with scheduled and actual times):
[transtats.bts.gov](https://transtats.bts.gov/DatabaseInfo.asp?QO_VQ=EFD), July 2025, 631 428 flights.

```bash
# download the month (zip) from BTS, then:
python3 ai/build_dataset.py On_Time_Reporting_..._2025_7.zip   # -> data/connections_bts.csv
python3 ai/train.py                                            # needs numpy pandas scikit-learn
```

- **Connection** = a flight arriving at a hub + a flight of the same airline
  leaving 45–180 min later (scheduled), different aircraft. Hubs: ATL (Delta),
  DFW and CLT (American), DEN and ORD (United). 4 random departures per arrival.
- **Label "missed"** = the REAL gate-to-gate time (actual departure of the 2nd
  flight − actual arrival of the 1st) < 45 min, or the 1st flight was diverted.
- **Result:** 243 975 real connections, 11.3 % missed.

Every time is real. The one assumption is the **minimum connection time
(45 min)**: our airport is international (real international MCTs are 60–85 min,
US domestic ~30–45 min). With 30 min the model is as good (ROC-AUC 0.96) but
fewer connections are missed (9.3 %).

### Inputs = only what is known when the flight takes off

| Feature | Meaning |
| --- | --- |
| `delay_min` | departure delay of the arriving flight |
| `taxi_out_min` | its taxi-out at the origin |
| `block_min` | its scheduled gate-to-gate duration |
| `sched_conn_min` | scheduled connection time at the hub |
| `arr_hour` | scheduled arrival hour (congestion) |
| `next_ac_delay` | delay of the aircraft that will fly the next flight, if it already left (a late next flight saves connections) |

The **arrival delay is not used**: it is unknown when the AI is asked. Using it
would be cheating (data leakage) and give fake scores.

### Results (`ai/results.txt`)

Split **by date** (a random split would leak: one flight appears in several
connections): train days 1–16, validation 17–23 (choose the threshold), test 24–31.

| Method (test days 24–31) | ROC-AUC | PR-AUC | Precision | Recall | F1 | false alarms |
| --- | --- | --- | --- | --- | --- | --- |
| Rule: remaining time < 45 min (watchdog-like) | 0.884 | 0.528 | 0.61 | 0.83 | 0.706 | 3738 |
| Old `ai_stub` formula | 0.931 | 0.709 | 0.69 | 0.78 | 0.732 | 2465 |
| Logistic regression | 0.946 | 0.800 | 0.69 | 0.82 | 0.751 | 2558 |
| Random forest | 0.958 | 0.826 | 0.73 | 0.79 | 0.757 | 2063 |
| **Gradient boosting (kept)** | **0.960** | **0.832** | **0.75** | 0.76 | **0.758** | **1788** |

(7 078 real missed connections in the test days.)

- With about the same detection as the old formula (recall 0.76 vs 0.78), the
  model gives **27 % fewer false alarms** (1 788 vs 2 465): fewer flights held
  for nothing. PR-AUC (the right measure with 11 % positives) 0.71 → 0.83.
- The gain over simple rules is real but moderate: delay and slack explain most
  of it. Accuracy is not reported: "never missed" alone would score 89 %.
- **The threshold matters.** With real probabilities the old 0.70 would miss
  many connections; 0.40 is chosen on validation days and sent by the AI node
  (`threshold` in `AI_RISK`), so `decision_node` no longer hard-codes it.

**Inference:** sklearn ~1 ms per call; our export in pure Python **~25 µs**
(99th percentile ~40 µs), no ML library at run time. 100 trees × depth ≤ 6 =
at most 600 comparisons: the worst case is **bounded**. The logistic regression
is also exported in C (`include/risk_model.h`, 6 multiply-adds + 1 exp) for
edge use and milestone 6.

### From the system's data to the model (`python/risk_model.py`)

| Model input | From |
| --- | --- |
| `delay_min` | `delay_min` + `queue_min` (security re-check) + 5 min if the gate is DOWN |
| `sched_conn_min` | `conn_min + delay_min` (= next departure − scheduled arrival) |
| `arr_hour` | flight replica (`sched_min / 60`) |
| others | training median |

Assumption to state: in US hubs connecting passengers stay airside, so the data
contain no security queue or gate change. We convert them into minutes lost,
which act like extra delay. Scenario: TU701 0.58 → HOLD (new gate G15),
TU702 0.02 → NO_HOLD, TU703 0.44 → HOLD.

**Limits:** US domestic data, one month (summer); no passenger counts; the
minimum connection time and the local penalties are assumptions; the risk is a
probability and can be wrong — hence the watchdog fallback after 200 ms.

## Milestone 6 — AI-driven scheduling, on a real burst

**Mechanism (framework):** `T_decide` uses `.queue = RT_QUEUE_URGENCY` and
`rt_task_trigger_ex(task, msg, 0, risk)`: pending decisions are served by
decreasing risk. Priorities **between** tasks stay fixed (Deadline Monotonic).

**Experiment:** `./build/ai_sched` (`sudo` for SCHED_FIFO). The burst is REAL:
the test-day hour with the most delayed arrivals (Atlanta, July 31 2025,
21:00–21:59), 30 connections never used in training, of which 11 were really
missed. Same burst, two executions: FIXED (arrival order) vs AI (risk first).
Each decision = the 3 actions of the subject: gate search (2 ms), passenger path
(2 ms), notification (1 ms), so C = 5 ms; D = 100 ms; R = event → passengers
notified. Per-job results: `build/ai_sched.csv`.
A warm-up run (not measured) comes first; results are stable between runs
(±1 ms). Numbers above are without `sudo`: rerun `sudo ./build/ai_sched` for the report.

| Load | Mode | really MISSED: avg R / max R / deadlines lost | really made it: avg R / deadlines lost |
| --- | --- | --- | --- |
| normal, 12 connections (60 ms ≤ D) | FIXED | 50.7 / 64.4 ms / 0 of 4 | 30.1 ms / 0 of 8 |
| | AI | **17.0 / 24.5 ms / 0 of 4** | 47.0 ms / 0 of 8 |
| overload, 30 connections (150 ms > D) | FIXED | 97.7 / 154.6 ms / **6 of 11** | 72.9 ms / 5 of 19 |
| | AI | **41.7 / 114.5 ms / 1 of 11** | 105.3 ms / 10 of 19 |

`T_monitor` (periodic, T = D = 20 ms, highest priority): 0 misses in every run.

**What to say at the defense:**

1. **Normal load:** the guarantee comes from the analysis, not the AI: the burst
   needs N·C = 60 ms ≤ D, so every job meets D **in any order**. The AI only
   reorders: the passengers who really were in trouble are notified ~67 %
   faster (57 % under overload); the others later, still within D.
2. **Overload:** no order saves every deadline (150 ms of work, 100 ms of D):
   11 deadlines are lost in both runs. The AI chooses **which**: 1 truly missed
   connection loses its deadline instead of 6.
3. **"Intelligent priority" ≠ guarantee.** DL2541 was really missed but the
   model gave it 0.38: it was served late and lost its deadline. The AI is
   probabilistic; it only orders jobs inside one task, critical tasks keep their
   fixed priorities, and the watchdog bounds the decision time if the AI is late.
