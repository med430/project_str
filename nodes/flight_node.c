/* flight_node.c — NODE A: Flight Monitor.
 *
 * Usage: ./build/flight_node [host] [port] [run_seconds, 0 = forever]     (from the project folder)
 *
 * OWNER of: flights (data/flights.csv), passenger groups (data/pax_groups.jsonl)
 *
 * T1 flight_monitor  PERIODIC  T=100ms D=100ms  HIGH
 *    Detects delays reported since the last period and publishes FLIGHT_DELAY
 *    with everything the AI needs. Detection latency is therefore <= T = 100 ms.
 *
 * Handlers (short, on the bus thread):
 *    DELAY_REPORTED -> update the flight (owner) + mark it for T1
 *    QUEUE_UPDATE   -> remember the security queue length
 *    DECISION       -> apply the decision to the flight (new gate, status)
 */
#define _GNU_SOURCE
#include "events.h"
#include "rt_bus.h"
#include "rt_log.h"
#include "rt_table.h"
#include "rt_task.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define PEOPLE_PER_MIN 10          /* security throughput: 120 people -> 12 min */

static rt_table_t *g_flights, *g_groups;
static int         g_queue_people = 50;

/* delays reported but not yet announced by T1 */
typedef struct { char flight[8]; int64_t t0; } pending_t;
static pending_t       g_pending[32];
static int             g_npending;
static pthread_mutex_t g_mx = PTHREAD_MUTEX_INITIALIZER;

/* ---- T1: periodic monitor ------------------------------------------------- */
static void flight_monitor(rt_task_t *self, const rt_msg_t *trigger, void *ctx) {
    (void)self; (void)trigger; (void)ctx;
    pending_t todo[32];
    pthread_mutex_lock(&g_mx);
    int n = g_npending;
    memcpy(todo, g_pending, sizeof(pending_t) * (size_t)n);
    g_npending = 0;
    int queue_min = g_queue_people / PEOPLE_PER_MIN;
    pthread_mutex_unlock(&g_mx);

    for (int i = 0; i < n; i++) {
        flight_t f;
        if (rt_table_get(g_flights, todo[i].flight, &f) < 0) continue;
        int conn_min = f.next_dep_min - (f.sched_min + f.delay_min);
        char p[512];
        snprintf(p, sizeof p,
            "{\"flight\":\"%s\",\"delay_min\":%d,\"pax\":%d,\"transfer_pax\":%d,"
            "\"gate\":\"%s\",\"next_flight\":\"%s\",\"conn_min\":%d,\"queue_min\":%d,"
            "\"t0\":%lld}",
            f.id, f.delay_min, f.pax, f.transfer_pax, f.gate, f.next_flight,
            conn_min, queue_min, (long long)todo[i].t0);
        rt_bus_publish(EV_FLIGHT_DELAY, "*", p);
        rt_log("detected %s +%d min: %d min left for %d passengers to %s",
               f.id, f.delay_min, conn_min, f.transfer_pax, f.next_flight);
    }
}

/* ---- T2: periodic passenger queue monitor -------------------------------- */
static void queue_monitor(rt_task_t *self, const rt_msg_t *trigger, void *ctx) {
    (void)self; (void)trigger; (void)ctx;
    pthread_mutex_lock(&g_mx);
    int people = g_queue_people;
    pthread_mutex_unlock(&g_mx);
    rt_log("security queue: %d people (~%d min)", people, people / PEOPLE_PER_MIN);
}

/* ---- handlers ------------------------------------------------------------- */
static void on_delay_reported(const rt_msg_t *m, void *ctx) {
    (void)ctx;
    char id[8];
    double delay = 0;
    flight_t f;
    if (json_get_str(m->payload, "flight", id, sizeof id) < 0 || rt_table_get(g_flights, id, &f) < 0) return;
    json_get_num(m->payload, "delay_min", &delay);
    f.delay_min = (int)delay;
    snprintf(f.status, sizeof f.status, "DELAYED");
    rt_table_update(g_flights, &f);                  /* owner -> FLIGHT_UPDATED */

    pthread_mutex_lock(&g_mx);
    if (g_npending < 32) {
        snprintf(g_pending[g_npending].flight, 8, "%s", id);
        g_pending[g_npending++].t0 = m->ts_us;       /* end-to-end starts at the report */
    }
    pthread_mutex_unlock(&g_mx);
}

static void on_queue(const rt_msg_t *m, void *ctx) {
    (void)ctx;
    double people;
    if (json_get_num(m->payload, "people", &people) < 0) return;
    pthread_mutex_lock(&g_mx);
    g_queue_people = (int)people;
    pthread_mutex_unlock(&g_mx);
}

static void on_decision(const rt_msg_t *m, void *ctx) {
    (void)ctx;
    char id[8], gate[8] = "", action[32] = "";
    flight_t f;
    if (json_get_str(m->payload, "flight", id, sizeof id) < 0 || rt_table_get(g_flights, id, &f) < 0) return;
    json_get_str(m->payload, "gate", gate, sizeof gate);
    json_get_str(m->payload, "action", action, sizeof action);
    if (gate[0] && strcmp(gate, "NONE")) snprintf(f.gate, sizeof f.gate, "%s", gate);
    snprintf(f.status, sizeof f.status, "%s", action);
    rt_table_update(g_flights, &f);
    rt_log("applied decision: %s -> gate %s, %s", id, f.gate, action);
}

int main(int argc, char **argv) {
    const char *host = argc > 1 ? argv[1] : "127.0.0.1";
    int port = argc > 2 ? atoi(argv[2]) : 5000;
    int run_s = argc > 3 ? atoi(argv[3]) : 4;

    rt_log_init("flight");
    g_flights = rt_table_create(&rt_ent_flight, 64);
    g_groups = rt_table_create(&rt_ent_pax_group, 64);
    if (rt_table_load(g_flights, "data/flights.csv") < 0) return 1;
    rt_table_load(g_groups, "data/pax_groups.jsonl");

    rt_task_create(&(rt_task_cfg_t){
        .name = "flight_monitor", .kind = RT_PERIODIC, .period_ms = 100,
        .deadline_ms = 100, .wcet_ms = 1, .crit = RT_CRIT_HIGH, .priority = 80,
        .fn = flight_monitor });
    rt_task_create(&(rt_task_cfg_t){
        .name = "queue_monitor", .kind = RT_PERIODIC, .period_ms = 500,
        .deadline_ms = 500, .wcet_ms = 1, .crit = RT_CRIT_MED, .priority = 50,
        .fn = queue_monitor });

    if (rt_bus_connect(host, port, "flight") < 0) return 1;
    rt_table_own(g_flights);
    rt_table_own(g_groups);
    rt_bus_subscribe(EV_DELAY_REPORTED, on_delay_reported, NULL);
    rt_bus_subscribe(EV_QUEUE_UPDATE, on_queue, NULL);
    rt_bus_subscribe(EV_DECISION, on_decision, NULL);
    rt_bus_start();

    rt_run(run_s);                           /* 0 = until Ctrl+C / docker stop */
    rt_task_stop_all();
    rt_task_print_stats();
    rt_bus_close();
    return 0;
}
