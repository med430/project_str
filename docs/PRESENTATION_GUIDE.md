# Presentation-Day Guide

## What to show

Aim for a **5–7 minute demo**. The project details and full results are in the
[final report](./FINAL_REPORT.md).

### 1. Start clean

With Docker Desktop running, open PowerShell in the project folder and run:

```powershell
docker compose down
docker compose up --build -d
docker compose ps
```

Show that the broker and project nodes are running. Open
[http://localhost:8080](http://localhost:8080).

### 2. Run the main scenario

In a second PowerShell window, run:

```powershell
docker compose run --rm inject data/scenario.jsonl
```

On the dashboard, point out:

- The security queue update.
- **G12** changing to **DOWN**.
- **TU701** being reassigned to **G15** and receiving a `HOLD_CONNECTION`
  decision.
- The other flights' decisions and the event-to-decision timing.

Explain that the gate is marked down **before** the flight delay arrives; that
order is what demonstrates the reassignment.

### 3. Show the interface

After the scripted scenario, use a dashboard control to send a queue update or
delay for another flight. Point out that the dashboard reflects the event and
resulting decision. The script demonstrates the full workflow reliably; the
control shows that the interface can also trigger events.

### 4. Explain the project results

Use the report's tables to briefly explain:

- Synchronization preventing gate-allocation conflicts, and PIP/PCP reducing
  priority inversion.
- The RM/DM/EDF/LLF scheduling comparison.
- How risk-based scheduling changes which passengers are served first.
- The 16-flight burst results.

Be candid: the Docker Desktop timing tests are demonstrations, not hard
real-time guarantees. The small SCHED_FIFO comparison was inconsistent under
burst load, so do not claim it always makes the whole system faster.

### 5. Optional: show the burst test

If there is time, reset the system first, then run:

```powershell
docker compose down
docker compose up -d
docker compose run --rm inject data/scenario_overload.jsonl
```

This sends a burst of 16 delay events. It changes the live state, so keep it
optional rather than using it instead of the main demo.

## Short explanation to rehearse

> A flight delay is detected by the flight node, routed through the broker,
> scored by the AI, and handled by a real-time decision task. If its gate is
> down, the synchronized gate pool reserves another one. The dashboard lets us
> observe the flow live. Our timings are measured results on Docker Desktop,
> not hard real-time guarantees.
