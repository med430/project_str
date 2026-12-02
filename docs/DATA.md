# Data — define once, load from any file, one owner

## 1. Define: `include/entities.def`

```c
#define GATE_FIELDS(X, S) \
    X(S, STR, id,       8)  /* the FIRST field is the key (a STR) */ \
    X(S, STR, terminal, 4)  \
    X(S, INT, walk_min, 0)  \
    X(S, STR, state,    8)  \
    X(S, STR, flight,   8)
```

Types: `STR` (text, length includes the final `\0`), `INT`, `NUM` (decimal).
Register it: `E(gate, GATE_FIELDS)` in `RT_ENTITIES`.

Generated for you:

| You get | Example |
| --- | --- |
| C struct | `gate_t g; g.walk_min` |
| Descriptor | `rt_ent_gate` |
| JSON | `rt_ent_to_json(&rt_ent_gate, &g, buf, n)`, `rt_ent_from_json(...)` |
| Loading | `RT_LOAD("data/gates.json", gate, array)` |
| Update event | `GATE_UPDATED` |
| Python class | `entities.Gate` (`make entities`) |

**Add a field:** one line in `entities.def`, then `make`. C and Python follow.

## 2. Load: three formats, same result

| Extension | Format | Best for |
| --- | --- | --- |
| `.csv` | header = field names, one row per object | tables edited in Excel |
| `.json` | one object, or an array of objects | structured config |
| `.jsonl` | one object per line | logs, generated data, scenarios |

Missing fields stay `0` / `""`; unknown columns are ignored with a warning.
Lines starting with `#` are comments in `.csv`. CSV cells cannot contain commas.

```c
flight_t flights[32];
int n = RT_LOAD("data/flights.csv", flight, flights);
```
```python
from entities import Flight, load
flights = load("data/flights.csv", Flight)
```

## 3. Share: one owner, replicas everywhere (`rt_table.h`)

| Entity | Owner | File | Replicas in |
| --- | --- | --- | --- |
| flight | flight_node | `data/flights.csv` | decision, deicing, monitor |
| pax_group | flight_node (until a passengers node exists) | `data/pax_groups.jsonl` | monitor |
| gate | decision_node | `data/gates.json` | monitor |
| deice_pad | deicing_node | `data/deice_pads.csv` | — |

Rules:
1. **One owner per entity.** `rt_table_update` refuses on a non-owner node.
2. The owner publishes `<ENTITY>_UPDATED` with the whole object on every change.
3. Replicas apply those events. A late node sends `SNAPSHOT_REQUEST` and catches up.
4. Real-time tasks read their local table (`rt_table_get`), never the network.

To change data you don't own, send an event to the owner (e.g. `DECISION` → flight_node
updates the flight's gate).

```c
rt_table_t *gates = rt_table_create(&rt_ent_gate, 32);
rt_table_load(gates, "data/gates.json");   // owner only
rt_table_own(gates);                       // after rt_bus_connect, before rt_bus_start

rt_table_t *flights = rt_table_create(&rt_ent_flight, 64);
rt_table_replicate(flights);

flight_t f;
if (rt_table_get(flights, "TU701", &f) == 0) { ... f.transfer_pax ... }
```

## 4. Scenarios: `data/*.jsonl`

One event per line, played by `python3 python/inject.py FILE`:

```json
{"at_ms": 1000, "type": "DELAY_REPORTED", "payload": {"flight": "TU701", "delay_min": 20}}
```

## Times

Minutes since midnight (10:20 → 620) unless the field name ends in `_ms`.
