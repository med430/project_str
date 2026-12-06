/* decision_node.c — NODE C: Decision / Scheduler.
 *
 * Usage: ./build/decision_node [host] [port] [run_seconds, 0 = forever]
 *
 * Tasks:
 *   T_forward   SPORADIC        D=50ms   HIGH  FLIGHT_DELAY -> AI_REQUEST (to node "ai")
 *   T_decide    SPORADIC        D=100ms  HIGH  AI_RISK -> reserve gate + DECISION
 *   T_watchdog  PERIODIC T=50ms D=50ms   HIGH  AI too slow (>200ms)? -> rule-based fallback
 *   T_snapshot  PERIODIC T=1s   D=1s     LOW   publishes GATES_STATE for the screens
 *
 * Scheduling: priorities by Deadline Monotonic; pending decisions ordered by
 * the AI's risk (RT_QUEUE_URGENCY); gate pool mutex with PIP.
 *
 * Key idea for the defense: the AI is probabilistic and may be late, but the
 * watchdog guarantees a decision within a bounded time anyway.
 *
 * Data: REPLICA of flights (read locally, never over the network),
 *       OWNER of gates (data/gates.json): publishes GATE_UPDATED on every change.
 * Shared resource: the gate pool (semaphore + mutex) built from the gate table.
 */
#define _GNU_SOURCE
#include "events.h"
#include "rt_bus.h"
#include "rt_log.h"
#include "rt_resource.h"
#include "rt_table.h"
#include "rt_task.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define AI_TIMEOUT_MS  200
#define RISK_THRESHOLD 0.70   /* default; the AI sends its own tuned "threshold" (milestone 2) */
#define MAX_PENDING    16

static rt_pool_t  *g_gates;          /* synchronization: who may take a gate   */
static rt_table_t *g_gate_tab;       /* published state of the gates (owner)   */
static rt_table_t *g_flights;        /* replica of the flights (flight_node)   */
static rt_task_t *g_t_forward, *g_t_decide;

/* requests sent to the AI and not answered yet */
typedef struct { int used; char flight[8]; char payload[RT_PAYLOAD_LEN]; int64_t sent_us; } pending_t;
static pending_t       g_pending[MAX_PENDING];
static pthread_mutex_t g_pending_mx = PTHREAD_MUTEX_INITIALIZER;

/* change one gate in the gate table (this node is its owner) */
static void set_gate(const char *id, const char *state, const char *flight) {
    gate_t g;
    if (rt_table_get(g_gate_tab, id, &g) < 0) return;
    snprintf(g.state, sizeof g.state, "%s", state);
    snprintf(g.flight, sizeof g.flight, "%s", flight);
    rt_table_update(g_gate_tab, &g);
}

/* ---- the decision itself (shared by AI path and fallback) ----------------- */
static void decide(const char *payload, double risk, const char *source) {
    char flight[8] = "", gate[8] = "", next[8] = "", new_gate[16];
    double t0 = 0;
    json_get_str(payload, "flight", flight, sizeof flight);
    json_get_str(payload, "gate", gate, sizeof gate);
    json_get_str(payload, "next_flight", next, sizeof next);
    json_get_num(payload, "t0", &t0);
    double threshold = RISK_THRESHOLD;                   /* tuned on validation data by ai/train.py */
    json_get_num(payload, "threshold", &threshold);

    snprintf(new_gate, sizeof new_gate, "%s", gate);
    if (rt_pool_state(g_gates, gate) == RT_RES_DOWN) {           /* need a new gate */
        if (rt_pool_acquire(g_gates, flight, new_gate, sizeof new_gate, 50) < 0)
            snprintf(new_gate, sizeof new_gate, "NONE");
        else {
            rt_log("%s: gate %s down -> reserved %s", flight, gate, new_gate);
            set_gate(new_gate, "BUSY", flight);          /* owner publishes GATE_UPDATED */
            set_gate(gate, "DOWN", "");                  /* the old gate no longer has it */
        }
    }

    flight_t f;                                          /* local replica: no network */
    if (rt_table_get(g_flights, flight, &f) == 0)
        rt_log("%s: %d passengers aboard, %d connecting to %s", flight, f.pax, f.transfer_pax, f.next_flight);

    const char *action = risk >= threshold ? "HOLD_CONNECTION" : "NO_HOLD";
    double e2e_ms = t0 > 0 ? (rt_wall_us() - (int64_t)t0) / 1000.0 : -1;
    char out[512];
    snprintf(out, sizeof out,
        "{\"flight\":\"%s\",\"gate\":\"%s\",\"next_flight\":\"%s\",\"action\":\"%s\","
        "\"risk\":%.3f,\"source\":\"%s\",\"e2e_ms\":%.3f}",
        flight, new_gate, next, action, risk, source, e2e_ms);
    rt_bus_publish(EV_DECISION, "*", out);
    rt_log("DECISION %s: %s, gate %s, risk %.2f (%s) — event->decision %.2f ms",
           flight, action, new_gate, risk, source, e2e_ms);
}

/* ---- tasks ---------------------------------------------------------------- */
static void t_forward(rt_task_t *self, const rt_msg_t *m, void *ctx) {
    (void)self; (void)ctx;
    pthread_mutex_lock(&g_pending_mx);
    for (int i = 0; i < MAX_PENDING; i++)
        if (!g_pending[i].used) {
            g_pending[i].used = 1;
            json_get_str(m->payload, "flight", g_pending[i].flight, sizeof g_pending[i].flight);
            snprintf(g_pending[i].payload, RT_PAYLOAD_LEN, "%s", m->payload);
            g_pending[i].sent_us = rt_now_us();
            break;
        }
    pthread_mutex_unlock(&g_pending_mx);
    rt_bus_publish(EV_AI_REQUEST, "ai", m->payload);   /* same features, to node "ai" */
}

static void t_decide(rt_task_t *self, const rt_msg_t *m, void *ctx) {
    (void)self; (void)ctx;
    char flight[8] = "";
    double risk = 0;
    json_get_str(m->payload, "flight", flight, sizeof flight);
    json_get_num(m->payload, "risk", &risk);

    int was_pending = 0;
    pthread_mutex_lock(&g_pending_mx);
    for (int i = 0; i < MAX_PENDING; i++)
        if (g_pending[i].used && strcmp(g_pending[i].flight, flight) == 0) {
            g_pending[i].used = 0;
            was_pending = 1;
            break;
        }
    pthread_mutex_unlock(&g_pending_mx);

    if (!was_pending) { rt_log("late AI answer for %s ignored (fallback already used)", flight); return; }
    decide(m->payload, risk, "ai");
}

static void t_watchdog(rt_task_t *self, const rt_msg_t *trigger, void *ctx) {
    (void)self; (void)trigger; (void)ctx;
    pending_t late[MAX_PENDING];
    int n = 0;
    int64_t now = rt_now_us();
    pthread_mutex_lock(&g_pending_mx);
    for (int i = 0; i < MAX_PENDING; i++)
        if (g_pending[i].used && now - g_pending[i].sent_us > AI_TIMEOUT_MS * 1000) {
            late[n++] = g_pending[i];
            g_pending[i].used = 0;
        }
    pthread_mutex_unlock(&g_pending_mx);

    for (int i = 0; i < n; i++) {   /* simple deterministic rule instead of the AI */
        double conn = 0, delay = 0;
        json_get_num(late[i].payload, "conn_min", &conn);
        json_get_num(late[i].payload, "delay_min", &delay);
        rt_log("AI timeout for %s -> rule-based fallback", late[i].flight);
        decide(late[i].payload, conn < 40 ? 0.8 : 0.2, "fallback");
    }
}

static void t_snapshot(rt_task_t *self, const rt_msg_t *trigger, void *ctx) {
    (void)self; (void)trigger; (void)ctx;
    char json[256];
    rt_pool_to_json(g_gates, json, sizeof json);
    rt_bus_publish(EV_GATES_STATE, "*", json);
}

/* ---- bus handlers: only hand the event to a task -------------------------- */
static void on_delay(const rt_msg_t *m, void *ctx)   { (void)ctx; rt_task_trigger(g_t_forward, m); }
/* milestone 6: the AI's risk orders the pending decisions (most at risk first) */
static void on_ai_risk(const rt_msg_t *m, void *ctx) {
    (void)ctx;
    double risk = 0;
    json_get_num(m->payload, "risk", &risk);
    rt_task_trigger_ex(g_t_decide, m, 0, risk);
}
static void on_gate_down(const rt_msg_t *m, void *ctx) {
    (void)ctx;
    char gate[8];
    if (json_get_str(m->payload, "gate", gate, sizeof gate) < 0) return;
    rt_pool_set_down(g_gates, gate);
    gate_t g;
    if (rt_table_get(g_gate_tab, gate, &g) == 0) set_gate(gate, "DOWN", g.flight);
}

int main(int argc, char **argv) {
    const char *host = argc > 1 ? argv[1] : "127.0.0.1";
    int port = argc > 2 ? atoi(argv[2]) : 5000;
    int run_s = argc > 3 ? atoi(argv[3]) : 4;

    rt_log_init("decision");
    /* gates come from a data file; the pool is built from the same rows */
    g_gate_tab = rt_table_create(&rt_ent_gate, 32);
    g_flights = rt_table_create(&rt_ent_flight, 64);
    int ngates = rt_table_load(g_gate_tab, "data/gates.json");
    if (ngates <= 0) return 1;
    gate_t gates[32];
    const char *ids[32];
    for (int i = 0; i < ngates; i++) { rt_table_at(g_gate_tab, i, &gates[i]); ids[i] = gates[i].id; }
    g_gates = rt_pool_create("gates", ids, ngates, 1 /* synchronized */);
    rt_pool_set_protocol(g_gates, RT_PROTO_PIP, 0);   /* no priority inversion on the gates */
    for (int i = 0; i < ngates; i++) {
        if (!strcmp(gates[i].state, "BUSY")) rt_pool_take(g_gates, gates[i].id, gates[i].flight);
        if (!strcmp(gates[i].state, "DOWN")) rt_pool_set_down(g_gates, gates[i].id);
    }

    g_t_forward = rt_task_create(&(rt_task_cfg_t){
        .name = "T_forward", .kind = RT_SPORADIC, .period_ms = 0, .deadline_ms = 50,
        .wcet_ms = 1, .crit = RT_CRIT_HIGH, .priority = 85, .fn = t_forward });
    g_t_decide = rt_task_create(&(rt_task_cfg_t){
        .name = "T_decide", .kind = RT_SPORADIC, .period_ms = 0, .deadline_ms = 100,
        .wcet_ms = 5, .crit = RT_CRIT_HIGH, .priority = 90, .queue = RT_QUEUE_URGENCY,
        .fn = t_decide });
    rt_task_create(&(rt_task_cfg_t){
        .name = "T_watchdog", .kind = RT_PERIODIC, .period_ms = 50, .deadline_ms = 50,
        .wcet_ms = 1, .crit = RT_CRIT_HIGH, .priority = 70, .fn = t_watchdog });
    rt_task_create(&(rt_task_cfg_t){
        .name = "T_snapshot", .kind = RT_PERIODIC, .period_ms = 1000, .deadline_ms = 1000,
        .wcet_ms = 1, .crit = RT_CRIT_LOW, .priority = 10, .fn = t_snapshot });
    rt_task_apply_policy(RT_PRIO_DM);   /* priorities from deadlines (milestone 5) */

    if (rt_bus_connect(host, port, "decision") < 0) return 1;
    rt_table_own(g_gate_tab);
    rt_table_replicate(g_flights);
    rt_bus_subscribe(EV_FLIGHT_DELAY, on_delay, NULL);
    rt_bus_subscribe(EV_AI_RISK, on_ai_risk, NULL);
    rt_bus_subscribe(EV_GATE_DOWN, on_gate_down, NULL);
    rt_bus_start();

    rt_run(run_s);                           /* 0 = until Ctrl+C / docker stop */
    rt_task_stop_all();
    rt_task_print_stats();
    rt_bus_close();
    return 0;
}
