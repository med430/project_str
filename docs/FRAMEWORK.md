# Framework reference

## The building blocks

| Header | Purpose | Main calls |
| --- | --- | --- |
| `rt_bus.h` | Talk to other nodes | `rt_bus_connect`, `rt_bus_subscribe`, `rt_bus_publish`, `rt_bus_start` |
| `rt_msg.h` | Read payloads | `json_get_str`, `json_get_num`, `rt_msg_latency_us` |
| `rt_task.h` | Real-time tasks | `rt_task_create`, `rt_task_trigger(_ex)`, `rt_task_apply_policy`, `rt_task_print_stats` |
| `rt_resource.h` | Shared resources | `rt_pool_create`, `rt_pool_acquire`, `rt_pool_release`, `rt_pool_set_down` |
| `rt_sync.h` | Mutex with PIP / PCP | `rt_mutex_init` |
| `rt_entity.h` | Data model | `RT_LOAD`, `rt_ent_to_json`, `rt_ent_from_json` |
| `rt_table.h` | Shared state | `rt_table_get`, `rt_table_update`, `rt_table_own`, `rt_table_replicate` |
| `rt_sched.h` | Scheduling simulator | `sim_run`, `sim_analyze` (or the `schedsim` tool) |
| `rt_log.h` | Time + logs | `rt_log`, `rt_now_us`, `rt_wall_us` |
| `events.h` | Event names | `EV_...` |

## Patterns

**Node skeleton**
```c
rt_log_init("name");
/* 1. tables + pools   2. tasks (BEFORE subscribing) + rt_task_apply_policy */
rt_bus_connect(host, port, "name");
/* 3. rt_table_own / rt_table_replicate, rt_bus_subscribe */
rt_bus_start();
sleep(run_s);
rt_task_stop_all(); rt_task_print_stats(); rt_bus_close();
```

**Periodic task** (monitoring)
```c
static void t_watch(rt_task_t *self, const rt_msg_t *trigger, void *ctx) { /* trigger == NULL */ }
rt_task_create(&(rt_task_cfg_t){ .name = "T_watch", .kind = RT_PERIODIC, .period_ms = 500,
    .deadline_ms = 500, .wcet_ms = 1, .crit = RT_CRIT_LOW, .fn = t_watch });
```

**Sporadic task + handler** (reaction)
```c
static void t_react(rt_task_t *self, const rt_msg_t *m, void *ctx) { /* m = the event */ }
static void on_ev(const rt_msg_t *m, void *ctx) { rt_task_trigger(g_t_react, m); }  // one line
g_t_react = rt_task_create(&(rt_task_cfg_t){ .name = "T_react", .kind = RT_SPORADIC,
    .deadline_ms = 100, .wcet_ms = 2, .crit = RT_CRIT_HIGH, .fn = t_react });
rt_bus_subscribe(EV_SOMETHING, on_ev, NULL);
```

**Read a payload / publish**
```c
char flight[8]; double delay;
json_get_str(m->payload, "flight", flight, sizeof flight);
json_get_num(m->payload, "delay_min", &delay);          // numbers are double

char out[256];
snprintf(out, sizeof out, "{\"flight\":\"%s\",\"pad\":\"%s\"}", flight, pad);
rt_bus_publish(EV_DEICE_DECISION, "*", out);             // or a node name as dest
```
Publishing an entity: `rt_ent_to_json(&rt_ent_flight, &f, out, sizeof out)`.

**Shared resource**
```c
rt_pool_t *pool = rt_pool_create("pads", ids, n, 1);      // 1 = synchronized
if (rt_pool_acquire(pool, owner, id, sizeof id, timeout_ms) == 0) {
    ...
    rt_pool_release(pool, id);
}
```

**Shared data** — see [DATA.md](DATA.md): `rt_table_get` (read local copy),
`rt_table_update` (owner only).

## Task options

| Field | Meaning |
| --- | --- |
| `kind` | `RT_PERIODIC` (every `period_ms`) or `RT_SPORADIC` (on `rt_task_trigger`) |
| `deadline_ms`, `wcet_ms` | Relative deadline (checked on every job), estimated execution time |
| `crit` | `RT_CRIT_LOW / MED / HIGH` (documentation, report) |
| `priority` | 1–99 SCHED_FIFO, or computed by `rt_task_apply_policy(RT_PRIO_RM / RT_PRIO_DM)` |
| `queue` | Sporadic job order: `RT_QUEUE_FIFO`, `RT_QUEUE_EDF`, `RT_QUEUE_URGENCY` |

`rt_task_trigger_ex(t, msg, deadline_ms, urgency)` gives a job its own deadline
(for EDF) or urgency (e.g. the AI's risk, for `RT_QUEUE_URGENCY`).

Real-time priorities need `sudo`; without it, tasks run normally and a warning
is printed (everything else works).

## Rules

1. Handlers are one line: they trigger a task.
2. A real-time task never waits on the network and never blocks for long
   (pool timeout 0 or small).
3. Event names come from `events.h`; data from `entities.def` + files.
4. One owner per entity.
5. Python nodes for anything without a hard deadline (AI, screens, logs).
