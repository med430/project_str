# Events

Every message: `{"id", "type", "origin", "dest", "ts", "payload"}` — one JSON line.
`dest` = `"*"` (all subscribers of `type`) or a node name. `ts` = send time (µs).
Names are constants in `include/events.h` (C) and `rtbus.ev` (Python).

## Inputs (from `inject.py`, scenarios, the professor)

| Event | Payload | Consumed by |
| --- | --- | --- |
| `DELAY_REPORTED` | `flight, delay_min` | flight_node |
| `GATE_DOWN` | `gate` | decision_node |
| `QUEUE_UPDATE` | `zone, people` | flight_node (queue_min = people / 10) |
| `ICING_ALERT` | `flight, temp_c` | deicing_node |

## Produced by the nodes

| Event | From → to | Payload |
| --- | --- | --- |
| `FLIGHT_DELAY` | flight → decision | `flight, delay_min, pax, transfer_pax, gate, next_flight, conn_min, queue_min, t0` |
| `AI_REQUEST` | decision → `ai` | same as `FLIGHT_DELAY` |
| `AI_RISK` | ai → decision | same + `risk` (0–1), `threshold` (hold if `risk >= threshold`, tuned by `ai/train.py`), `infer_ms` |
| `DECISION` | decision → all | `flight, gate, next_flight, action (HOLD_CONNECTION / NO_HOLD), risk, source (ai / fallback), e2e_ms` |
| `GATES_STATE` | decision → all (every 1 s) | `{"G12":"DOWN","G15":"TU701",...}` |
| `DEICE_DECISION` | deicing → all | `flight, action (DEICE / WAIT), pad, from_gate` |

`t0` = time of the original report; `e2e_ms` = report → decision. It includes the
detection delay of flight_node's periodic monitor (≤ 100 ms).

## Shared data

| Event | Payload |
| --- | --- |
| `<ENTITY>_UPDATED` (`FLIGHT_UPDATED`, `GATE_UPDATED`, `PAX_GROUP_UPDATED`, `DEICE_PAD_UPDATED`) | the whole object (fields of `entities.def`) |
| `SNAPSHOT_REQUEST` | `entity` — the owner answers with one `<ENTITY>_UPDATED` per object |

## Protocol (handled by the framework)

`HELLO` (register a node name) and `SUB {"topic": T}` (subscribe; `"*"` = all).

## Adding an event

1. Constant in `include/events.h` and `python/rtbus.py`.
2. A row in this file: name, from → to, payload.
3. Publish with the constant, never a raw string.
