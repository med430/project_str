#define _GNU_SOURCE
#include "rt_task.h"
#include "rt_log.h"

#include <errno.h>
#include <signal.h>
#include <unistd.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define RT_QUEUE_LEN 32
#define RT_MAX_TASKS 32

struct rt_task {
    rt_task_cfg_t   cfg;
    pthread_t       th;
    atomic_int      running;
    /* sporadic job queue (unordered array; pop picks the best job) */
    rt_msg_t        q[RT_QUEUE_LEN];
    int64_t         q_release[RT_QUEUE_LEN], q_absd[RT_QUEUE_LEN];
    double          q_urg[RT_QUEUE_LEN];
    uint64_t        q_seq[RT_QUEUE_LEN], next_seq;
    int             qn;
    pthread_mutex_t mx;
    pthread_cond_t  cv;
    /* statistics */
    long            jobs, misses, dropped;
    int64_t         sum_resp_us, max_resp_us, max_exec_us;
};

static rt_task_t      *g_tasks[RT_MAX_TASKS];
static int             g_ntasks;
static pthread_mutex_t g_stats_mx = PTHREAD_MUTEX_INITIALIZER;

static void run_job(rt_task_t *t, const rt_msg_t *trigger, int64_t release_us, int64_t absd_us) {
    int64_t start = rt_now_us();
    t->cfg.fn(t, trigger, t->cfg.ctx);
    int64_t end = rt_now_us();
    int64_t resp = end - release_us, exec = end - start;

    pthread_mutex_lock(&g_stats_mx);
    t->jobs++;
    t->sum_resp_us += resp;
    if (resp > t->max_resp_us) t->max_resp_us = resp;
    if (exec > t->max_exec_us) t->max_exec_us = exec;
    int miss = end > absd_us;
    if (miss) t->misses++;
    pthread_mutex_unlock(&g_stats_mx);

    if (miss)
        rt_log("DEADLINE MISS %s: response %.2f ms > D=%.2f ms",
               t->cfg.name, resp / 1000.0, (absd_us - release_us) / 1000.0);
}

static void *periodic_main(void *arg) {
    rt_task_t *t = arg;
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    while (atomic_load(&t->running)) {
        int64_t release = (int64_t)next.tv_sec * 1000000 + next.tv_nsec / 1000;
        run_job(t, NULL, release, release + (int64_t)t->cfg.deadline_ms * 1000);
        next.tv_nsec += (long)t->cfg.period_ms * 1000000L;
        while (next.tv_nsec >= 1000000000L) { next.tv_nsec -= 1000000000L; next.tv_sec++; }
        int rc;
        do {
            rc = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
        } while (rc == EINTR && atomic_load(&t->running));
        if (rc != 0 && rc != EINTR) {
            rt_log("clock_nanosleep failed for %s: %s", t->cfg.name, strerror(rc));
            break;
        }
    }
    return NULL;
}

/* index of the next job to run, according to the task's queue policy */
static int pick_job(const rt_task_t *t) {
    int b = 0;
    for (int i = 1; i < t->qn; i++) {
        int better;
        switch (t->cfg.queue) {
        case RT_QUEUE_EDF:
            better = t->q_absd[i] < t->q_absd[b] ||
                     (t->q_absd[i] == t->q_absd[b] && t->q_seq[i] < t->q_seq[b]);
            break;
        case RT_QUEUE_URGENCY:
            better = t->q_urg[i] > t->q_urg[b] ||
                     (t->q_urg[i] == t->q_urg[b] && t->q_absd[i] < t->q_absd[b]);
            break;
        default:
            better = t->q_seq[i] < t->q_seq[b];
        }
        if (better) b = i;
    }
    return b;
}

static void *sporadic_main(void *arg) {
    rt_task_t *t = arg;
    for (;;) {
        pthread_mutex_lock(&t->mx);
        while (t->qn == 0 && atomic_load(&t->running)) pthread_cond_wait(&t->cv, &t->mx);
        if (!atomic_load(&t->running)) { pthread_mutex_unlock(&t->mx); break; }
        int b = pick_job(t);
        rt_msg_t msg = t->q[b];
        int64_t release = t->q_release[b], absd = t->q_absd[b];
        int last = --t->qn;                     /* fill the hole with the last job */
        t->q[b] = t->q[last];
        t->q_release[b] = t->q_release[last];
        t->q_absd[b] = t->q_absd[last];
        t->q_urg[b] = t->q_urg[last];
        t->q_seq[b] = t->q_seq[last];
        pthread_mutex_unlock(&t->mx);
        run_job(t, &msg, release, absd);
    }
    return NULL;
}

int rt_task_trigger_ex(rt_task_t *t, const rt_msg_t *msg, int deadline_ms, double urgency) {
    int rc = 0;
    int64_t now = rt_now_us();             /* release = arrival of the event */
    pthread_mutex_lock(&t->mx);
    if (t->qn == RT_QUEUE_LEN) {          /* overload: job is lost */
        t->dropped++;
        rc = -1;
    } else {
        int i = t->qn++;
        t->q[i] = *msg;
        t->q_release[i] = now;
        t->q_absd[i] = now + (int64_t)(deadline_ms > 0 ? deadline_ms : t->cfg.deadline_ms) * 1000;
        t->q_urg[i] = urgency;
        t->q_seq[i] = t->next_seq++;
        pthread_cond_signal(&t->cv);
    }
    pthread_mutex_unlock(&t->mx);
    return rc;
}

int rt_task_trigger(rt_task_t *t, const rt_msg_t *msg) {
    return rt_task_trigger_ex(t, msg, 0, 0.0);
}

void rt_task_apply_policy(rt_prio_policy_t policy) {
    if (policy == RT_PRIO_MANUAL) return;
    int order[RT_MAX_TASKS];
    for (int i = 0; i < g_ntasks; i++) order[i] = i;
    #define KEY(t) (policy == RT_PRIO_RM && (t)->cfg.period_ms > 0 ? (t)->cfg.period_ms : (t)->cfg.deadline_ms)
    for (int i = 1; i < g_ntasks; i++)                 /* insertion sort by key */
        for (int k = i; k > 0 && KEY(g_tasks[order[k]]) < KEY(g_tasks[order[k - 1]]); k--) {
            int tmp = order[k]; order[k] = order[k - 1]; order[k - 1] = tmp;
        }
    rt_log("priorities by %s (shorter %s = higher priority):",
           policy == RT_PRIO_RM ? "Rate Monotonic" : "Deadline Monotonic",
           policy == RT_PRIO_RM ? "period" : "deadline");
    int prio = 90, warned = 0;
    for (int r = 0; r < g_ntasks; r++) {
        rt_task_t *t = g_tasks[order[r]];
        if (r > 0 && KEY(t) != KEY(g_tasks[order[r - 1]]) && prio > 2) prio -= 2;
        t->cfg.priority = prio;
        struct sched_param sp = { .sched_priority = prio };
        int rc = pthread_setschedparam(t->th, SCHED_FIFO, &sp);
        if (rc == EPERM && !warned++) rt_log("  (no RT privileges: priorities recorded but not applied; use sudo)");
        rt_log("  %-16s key=%-5d -> priority %d", t->cfg.name, KEY(t), prio);
    }
    #undef KEY
}

rt_task_t *rt_task_create(const rt_task_cfg_t *cfg) {
    if (g_ntasks >= RT_MAX_TASKS) return NULL;
    rt_task_t *t = calloc(1, sizeof *t);
    t->cfg = *cfg;
    atomic_init(&t->running, 1);
    pthread_mutex_init(&t->mx, NULL);
    pthread_cond_init(&t->cv, NULL);
    void *(*entry)(void *) = cfg->kind == RT_PERIODIC ? periodic_main : sporadic_main;

    /* Try a real-time priority first (needs root / CAP_SYS_NICE). */
    pthread_attr_t attr;
    struct sched_param sp = { .sched_priority = cfg->priority > 0 ? cfg->priority : 1 };
    pthread_attr_init(&attr);
    pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&attr, SCHED_FIFO);
    pthread_attr_setschedparam(&attr, &sp);
    int rc = pthread_create(&t->th, &attr, entry, t);
    pthread_attr_destroy(&attr);
    if (rc == EPERM) {
        static int warned;
        if (!warned++) rt_log("no RT privileges: using SCHED_OTHER (run with sudo for SCHED_FIFO)");
        rc = pthread_create(&t->th, NULL, entry, t);
    }
    if (rc != 0) { free(t); return NULL; }

    g_tasks[g_ntasks++] = t;
    rt_log("task %-16s %s T=%dms D=%dms C=%dms prio=%d",
           cfg->name, cfg->kind == RT_PERIODIC ? "PERIODIC" : "SPORADIC",
           cfg->period_ms, cfg->deadline_ms, cfg->wcet_ms, cfg->priority);
    return t;
}

static volatile sig_atomic_t g_stop;
static void on_signal(int sig) { (void)sig; g_stop = 1; }

void rt_run(int seconds) {
    struct sigaction sa = { .sa_handler = on_signal };
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    for (int elapsed = 0; !g_stop && (seconds <= 0 || elapsed < seconds * 10); elapsed++)
        usleep(100 * 1000);
    if (g_stop) rt_log("stopping (signal received)");
}

void rt_task_stop_all(void) {
    for (int i = 0; i < g_ntasks; i++) {
        rt_task_t *t = g_tasks[i];
        pthread_mutex_lock(&t->mx);
        atomic_store(&t->running, 0);
        pthread_cond_broadcast(&t->cv);
        pthread_mutex_unlock(&t->mx);
    }
    for (int i = 0; i < g_ntasks; i++) pthread_join(g_tasks[i]->th, NULL);
}

void rt_task_print_stats(void) {
    static const char *crit[] = { "LOW", "MED", "HIGH" };
    printf("\n%-16s %-5s %5s %5s %5s %-4s %6s %9s %9s %9s %6s %7s\n",
           "task", "kind", "T", "D", "C", "crit", "jobs",
           "avgR(ms)", "maxR(ms)", "maxC(ms)", "miss", "dropped");
    for (int i = 0; i < g_ntasks; i++) {
        rt_task_t *t = g_tasks[i];
        printf("%-16s %-5s %5d %5d %5d %-4s %6ld %9.3f %9.3f %9.3f %6ld %7ld\n",
               t->cfg.name, t->cfg.kind == RT_PERIODIC ? "PER" : "SPO",
               t->cfg.period_ms, t->cfg.deadline_ms, t->cfg.wcet_ms, crit[t->cfg.crit],
               t->jobs, t->jobs ? t->sum_resp_us / 1000.0 / t->jobs : 0.0,
               t->max_resp_us / 1000.0, t->max_exec_us / 1000.0, t->misses, t->dropped);
    }
    fflush(stdout);
}
