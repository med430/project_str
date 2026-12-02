# Tutorial — build a feature with the framework

We build the **de-icing** feature: when a plane needs de-icing, give it a free
pad. Two pads, three planes at once: two get a pad, the third waits.
The finished code is `examples/deicing_node.c`; each STEP below matches a
`STEP` comment in it. Run it: `./run_tutorial.sh`.

## STEP 1 — Define the data (no C struct to write)

Add the entity to `include/entities.def`:

```c
#define DEICE_PAD_FIELDS(X, S) \
    X(S, STR, id,      8)   /* first field = key */ \
    X(S, STR, state,   8)   \
    X(S, STR, flight,  8)   \
    X(S, INT, fluid_l, 0)
```

and one line in `RT_ENTITIES`: `E(deice_pad, DEICE_PAD_FIELDS)`.
You now have `deice_pad_t`, JSON conversion, file loading and the event
`DEICE_PAD_UPDATED`. Run `make entities` for the Python class `DeicePad`.

Put the data in a file (`data/deice_pads.csv`), not in the code:

```
id,state,flight,fluid_l
PAD1,FREE,,1200
PAD2,FREE,,900
```

## STEP 2 — Name the events

In `include/events.h` (and `python/rtbus.py`):
`EV_ICING_ALERT` (input) and `EV_DEICE_DECISION` (output). Describe their payload
in `docs/EVENTS.md`.

## STEP 3 — Decide who owns what

| Data | Role of this node | Call |
| --- | --- | --- |
| de-icing pads | **owner**: only we change them | `rt_table_load` + `rt_table_own` |
| flights | **replica**: flight_node owns them | `rt_table_replicate` |

Inside tasks, read with `rt_table_get(g_flights, "TU701", &f)`: it is local
memory, so it never waits for the network. Change pads with `rt_table_update`
(it publishes `DEICE_PAD_UPDATED` for everyone).

## STEP 4 — Protect the shared resource

Two tasks must never give the same pad to two planes:

```c
g_pool = rt_pool_create("pads", ids, n, 1);     // counting semaphore + mutex
rt_pool_set_protocol(g_pool, RT_PROTO_PIP, 0);  // no priority inversion
rt_pool_acquire(g_pool, flight, pad, sizeof pad, 0);   // 0 = don't wait
```

## STEP 5 — React to events: a sporadic task

```c
static void on_icing(const rt_msg_t *m, void *ctx) { rt_task_trigger(g_t_deice, m); }
```

The handler is one line. The work is in `t_deice`, a **sporadic** task with a
deadline of 100 ms: read the flight (replica), take a pad, update the pad
(owner), publish `DEICE_DECISION`. No pad free? Publish `WAIT`: a real-time task
does not block waiting.

## STEP 6 — Periodic work: a periodic task

`t_pads` runs every 200 ms and frees the pads whose job is over
(`rt_pool_release` + `set_pad(..., "FREE")`).

## STEP 7 — Priorities and measurements

```c
rt_task_apply_policy(RT_PRIO_DM);   // shorter deadline = higher priority
...
rt_task_print_stats();              // jobs, response times, deadline misses
```

## Order in `main` (always the same)

1. load tables, create pools
2. create tasks, apply the priority policy
3. `rt_bus_connect` → `rt_table_own` / `rt_table_replicate` → `rt_bus_subscribe`
4. `rt_bus_start`, run, `rt_task_stop_all`, `rt_task_print_stats`

Create tasks **before** subscribing: an event could arrive before the task exists.

## The same in Python (no hard deadline)

```python
from rtbus import Node, ev
from entities import Flight, Replica

node = Node("my_node")
flights = Replica(node, Flight)          # local copy, always up to date

def on_icing(msg):
    f = flights.get(msg["payload"]["flight"])
    node.publish("MY_EVENT", {"flight": f.id, "gate": f.gate})

node.subscribe(ev.ICING_ALERT, on_icing)
node.run()
```

See `python/examples/monitor.py` for a complete Python node.

## Checklist for your feature

- [ ] Entity in `entities.def` + data file (if you have data)
- [ ] Events in `events.h`, `rtbus.py` and `docs/EVENTS.md`
- [ ] Owner of each entity decided (one owner only)
- [ ] Handlers = one line → sporadic tasks with a deadline
- [ ] Shared resources in a pool or behind `rt_mutex_init`
- [ ] A scenario file in `data/` + a run script, stats printed
