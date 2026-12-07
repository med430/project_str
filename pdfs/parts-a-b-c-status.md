## Overall status: Parts A, B, and C

| Part | Milestones | Status |
|---|---|---|
| **A** | M4 synchronization + M7 communication measurements | **M4 complete; M7 remaining** |
| **B** | M5 RM / DM / EDF scheduling | **Experiments complete; report draft needs review** |
| **C** | M8 integration, overload tests, final report | **Framework is in place; demonstrations and report assembly remain** |

### Part A — M4 + M7

**Already implemented:** the gate pool and its semaphore/mutex protection, the race demo, the priority-inversion demo, and message timestamps.

**Done in our work:** ran the race test (**200/200 conflicts without synchronization; 0/200 with it**) and priority-inversion test (**85.2 ms without protocol; 25.1 ms PIP; 25.2 ms PCP**). Drafted [M4-synchronization.tex](./M4-synchronization.tex).

**Remaining for Part A:** M7 measurements and its report section. The remaining-work checklist expects a message-load test, but it is not in the current [tests folder](../tests). Get it from the framework author/group, run the prescribed rates, save average and maximum latency, and do the two-PC test if available. If your assigned work is only M4/M5, confirm whether M7 belongs to someone else.

### Part B — M5

**Already implemented:** the RM/DM/EDF simulator and the baseline and overload task sets.

**Done in our work:** ran the baseline and overload comparisons, added [airport_dm.txt](../sched/examples/airport_dm.txt) for the urgent-alert case, and completed the hand calculations. Drafted [M5-scheduling.tex](./M5-scheduling.tex).

**Remaining:** replace “Your Name,” review the results and explanations, and compile the LaTeX on a machine with LaTeX installed. It was not compiled here because `pdflatex` is unavailable.

### Part C — M8 + final report

**Already implemented:** the Docker-based integrated system, nodes, event injection, and scenario infrastructure. Relevant entry points are documented in the [README](../README.md).

**Still to do:** rehearse the integrated demo with `.\str up` and the delay, gate-down, and queue events; record decisions, gate choices, and response times; run a real-system overload scenario; compare results with and without real-time privileges if feasible; then assemble the final report and limitations section using the M4/M5 results and the remaining parts.
