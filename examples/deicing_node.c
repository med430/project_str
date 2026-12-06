/* deicing_node.c — TUTORIAL: a complete feature built with the framework.
 *
 * Read it top to bottom with docs/TUTORIAL.md: each STEP matches a section.
 * Run it: ./run_tutorial.sh
 *
 * Feature: when a flight needs de-icing (ICING_ALERT), give it a free pad.
 * Two pads, three planes at once -> the third one waits, then gets a pad.
 *
 *   data      : deice_pad entity (entities.def) + data/deice_pads.csv   STEP 1
 *   tables    : OWNER of pads, REPLICA of flights                        STEP 3
 *   resource  : pool of pads (semaphore + mutex)                         STEP 4
 *   tasks     : T_deice (sporadic, per alert), T_pads (periodic)         STEP 5, 6
 *   events    : in ICING_ALERT -> out DEICE_DECISION, DEICE_PAD_UPDATED
 */
#define _GNU_SOURCE
#include "events.h"       /* event names: EV_ICING_ALERT, ...            */
#include "rt_bus.h"       /* talk to other nodes                         */
#include "rt_log.h"       /* timestamped logs                            */
#include "rt_resource.h"  /* pools protected by semaphore + mutex        */
#include "rt_table.h"     /* shared data: owner / replica                */
#include "rt_task.h"      /* real-time tasks on pthreads                 */

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define DEICE_MS       1000   /* a pad is busy 1 s (= 8 simulated minutes) */
#define FLUID_PER_JOB  150    /* litres used per plane                     */

/* ---- STEP 2: the node's state ---------------------------------------------- */
static rt_table_t *g_pads;      /* we OWN the pads: only we change them       */
static rt_table_t *g_flights;   /* REPLICA: flight_node owns them             */
static rt_pool_t  *g_pool;      /* who may take a pad right now               */
static rt_task_t  *g_t_deice;

static int64_t         g_busy_until[8];       /* when each pad becomes free   */
static char            g_pad_ids[8][8];
static int             g_npads;
static pthread_mutex_t g_mx = PTHREAD_MUTEX_INITIALIZER;

/* owner helper: change a pad and tell everyone (DEICE_PAD_UPDATED) */
static void set_pad(const char *id, const char *state, const char *flight, int fluid_delta) {
    deice_pad_t p;
    if (rt_table_get(g_pads, id, &p) < 0) return;
    snprintf(p.state, sizeof p.state, "%s", state);
    snprintf(p.flight, sizeof p.flight, "%s", flight);
    p.fluid_l += fluid_delta;
    rt_table_update(g_pads, &p);
}

/* ---- STEP 5: sporadic task, one job per ICING_ALERT ------------------------ */
static void t_deice(rt_task_t *self, const rt_msg_t *m, void *ctx) {
    (void)self; (void)ctx;
    char flight[8] = "", pad[16], out[256];
    json_get_str(m->payload, "flight", flight, sizeof flight);

    /* read shared data LOCALLY (replica): no network inside a real-time task */
    flight_t f;
    const char *gate = rt_table_get(g_flights, flight, &f) == 0 ? f.gate : "?";

    /* take a pad without waiting: a real-time task must not block for long */
    if (rt_pool_acquire(g_pool, flight, pad, sizeof pad, 0) < 0) {
        snprintf(out, sizeof out, "{\"flight\":\"%s\",\"action\":\"WAIT\"}", flight);
        rt_bus_publish(EV_DEICE_DECISION, "*", out);
        rt_log("%s: no pad free -> WAIT", flight);
        return;
    }
    set_pad(pad, "BUSY", flight, -FLUID_PER_JOB);
    pthread_mutex_lock(&g_mx);
    for (int i = 0; i < g_npads; i++)
        if (!strcmp(g_pad_ids[i], pad)) g_busy_until[i] = rt_now_us() + DEICE_MS * 1000;
    pthread_mutex_unlock(&g_mx);

    snprintf(out, sizeof out, "{\"flight\":\"%s\",\"pad\":\"%s\",\"from_gate\":\"%s\",\"action\":\"DEICE\"}",
             flight, pad, gate);
    rt_bus_publish(EV_DEICE_DECISION, "*", out);
    rt_log("%s (gate %s) -> %s", flight, gate, pad);
}

/* ---- STEP 6: periodic task, frees pads whose job is over ------------------- */
static void t_pads(rt_task_t *self, const rt_msg_t *trigger, void *ctx) {
    (void)self; (void)trigger; (void)ctx;
    int64_t now = rt_now_us();
    for (int i = 0; i < g_npads; i++) {
        pthread_mutex_lock(&g_mx);
        int done = g_busy_until[i] && now >= g_busy_until[i];
        if (done) g_busy_until[i] = 0;
        pthread_mutex_unlock(&g_mx);
        if (!done) continue;
        rt_pool_release(g_pool, g_pad_ids[i]);
        set_pad(g_pad_ids[i], "FREE", "", 0);
        rt_log("%s is free again", g_pad_ids[i]);
    }
}

/* ---- handler: one line, the work happens in the task ----------------------- */
static void on_icing(const rt_msg_t *m, void *ctx) { (void)ctx; rt_task_trigger(g_t_deice, m); }

int main(int argc, char **argv) {
    const char *host = argc > 1 ? argv[1] : "127.0.0.1";
    int port = argc > 2 ? atoi(argv[2]) : 5000;
    int run_s = argc > 3 ? atoi(argv[3]) : 3;
    rt_log_init("deicing");

    /* ---- STEP 3: tables (data loaded from a file, no data in the code) ---- */
    g_pads = rt_table_create(&rt_ent_deice_pad, 8);
    g_flights = rt_table_create(&rt_ent_flight, 64);
    g_npads = rt_table_load(g_pads, "data/deice_pads.csv");
    if (g_npads <= 0) return 1;

    /* ---- STEP 4: the shared resource, built from the same rows ------------ */
    const char *ids[8];
    for (int i = 0; i < g_npads; i++) {
        deice_pad_t p;
        rt_table_at(g_pads, i, &p);
        snprintf(g_pad_ids[i], sizeof g_pad_ids[i], "%s", p.id);
        ids[i] = g_pad_ids[i];
    }
    g_pool = rt_pool_create("pads", ids, g_npads, 1);
    rt_pool_set_protocol(g_pool, RT_PROTO_PIP, 0);

    /* ---- STEP 5-6: tasks (create them BEFORE subscribing) ----------------- */
    g_t_deice = rt_task_create(&(rt_task_cfg_t){
        .name = "T_deice", .kind = RT_SPORADIC, .deadline_ms = 100, .wcet_ms = 2,
        .crit = RT_CRIT_HIGH, .queue = RT_QUEUE_EDF, .fn = t_deice });
    rt_task_create(&(rt_task_cfg_t){
        .name = "T_pads", .kind = RT_PERIODIC, .period_ms = 200, .deadline_ms = 200,
        .wcet_ms = 1, .crit = RT_CRIT_MED, .fn = t_pads });
    rt_task_apply_policy(RT_PRIO_DM);        /* STEP 7: priorities from deadlines */

    /* ---- STEP 2: connect, declare data roles, subscribe, start ------------ */
    if (rt_bus_connect(host, port, "deicing") < 0) return 1;
    rt_table_own(g_pads);                    /* we answer snapshots for pads     */
    rt_table_replicate(g_flights);           /* we follow flight_node's flights  */
    rt_bus_subscribe(EV_ICING_ALERT, on_icing, NULL);
    rt_bus_start();

    rt_run(run_s);                           /* 0 = until Ctrl+C / docker stop */
    rt_task_stop_all();
    rt_task_print_stats();                   /* STEP 7: the measurements */
    rt_table_print(g_pads);
    rt_bus_close();
    return 0;
}
