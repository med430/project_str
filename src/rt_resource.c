#define _GNU_SOURCE
#include "rt_resource.h"
#include "rt_log.h"

#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define RT_POOL_MAX 16

struct rt_pool {
    char            name[32];
    int             n;
    char            ids[RT_POOL_MAX][16];
    rt_res_state_t  state[RT_POOL_MAX];
    char            owner[RT_POOL_MAX][32];
    int             sync;
    sem_t           free_count;    /* invariant: value == number of FREE slots */
    int             pending_down;  /* tokens owed after a FREE slot went DOWN  */
    pthread_mutex_t mx;
};

static void lock(rt_pool_t *p)   { if (p->sync) pthread_mutex_lock(&p->mx); }
static void unlock(rt_pool_t *p) { if (p->sync) pthread_mutex_unlock(&p->mx); }

static int find(rt_pool_t *p, const char *id) {
    for (int i = 0; i < p->n; i++) if (strcmp(p->ids[i], id) == 0) return i;
    return -1;
}

rt_pool_t *rt_pool_create(const char *name, const char *const *ids, int n, int synchronized) {
    rt_pool_t *p = calloc(1, sizeof *p);
    snprintf(p->name, sizeof p->name, "%s", name);
    p->n = n > RT_POOL_MAX ? RT_POOL_MAX : n;
    for (int i = 0; i < p->n; i++) {
        snprintf(p->ids[i], sizeof p->ids[i], "%s", ids[i]);
        p->state[i] = RT_RES_FREE;
    }
    p->sync = synchronized;
    sem_init(&p->free_count, 0, (unsigned)p->n);
    pthread_mutex_init(&p->mx, NULL);
    return p;
}

int rt_pool_set_protocol(rt_pool_t *p, rt_proto_t proto, int ceiling_prio) {
    pthread_mutex_destroy(&p->mx);
    return rt_mutex_init(&p->mx, proto, ceiling_prio);
}

int rt_pool_acquire(rt_pool_t *p, const char *owner, char *out_id, size_t n, int timeout_ms) {
    if (p->sync) {                         /* 1) wait until at least one is free */
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec += timeout_ms / 1000;
        ts.tv_nsec += (long)(timeout_ms % 1000) * 1000000L;
        if (ts.tv_nsec >= 1000000000L) { ts.tv_nsec -= 1000000000L; ts.tv_sec++; }
        if (sem_timedwait(&p->free_count, &ts) != 0) return -1;
    }

    lock(p);                               /* 2) critical section */
    int found = -1;
    for (int i = 0; i < p->n; i++)
        if (p->state[i] == RT_RES_FREE) { found = i; break; }
    if (found < 0) {                       /* our token belonged to a gate set DOWN */
        if (p->sync && p->pending_down > 0) p->pending_down--;
        unlock(p);
        return -1;
    }
    usleep(1000);  /* simulated "check gate state" delay = the race window */
    p->state[found] = RT_RES_BUSY;
    snprintf(p->owner[found], sizeof p->owner[found], "%s", owner);
    snprintf(out_id, n, "%s", p->ids[found]);
    unlock(p);
    return 0;
}

int rt_pool_take(rt_pool_t *p, const char *id, const char *owner) {
    int rc = -1;
    lock(p);
    int i = find(p, id);
    if (i >= 0 && p->state[i] == RT_RES_FREE && (!p->sync || sem_trywait(&p->free_count) == 0)) {
        p->state[i] = RT_RES_BUSY;
        snprintf(p->owner[i], sizeof p->owner[i], "%s", owner);
        rc = 0;
    }
    unlock(p);
    return rc;
}

void rt_pool_release(rt_pool_t *p, const char *id) {
    lock(p);
    int i = find(p, id);
    if (i >= 0 && p->state[i] == RT_RES_BUSY) {
        p->state[i] = RT_RES_FREE;
        p->owner[i][0] = '\0';
        if (p->sync) sem_post(&p->free_count);
    }
    unlock(p);
}

void rt_pool_set_down(rt_pool_t *p, const char *id) {
    lock(p);
    int i = find(p, id);
    if (i >= 0 && p->state[i] != RT_RES_DOWN) {
        if (p->state[i] == RT_RES_FREE && p->sync && sem_trywait(&p->free_count) != 0)
            p->pending_down++;             /* a waiter already holds that token */
        p->state[i] = RT_RES_DOWN;
        rt_log("pool %s: %s is DOWN", p->name, id);
    }
    unlock(p);
}

void rt_pool_set_up(rt_pool_t *p, const char *id) {
    lock(p);
    int i = find(p, id);
    if (i >= 0 && p->state[i] == RT_RES_DOWN) {
        p->state[i] = RT_RES_FREE;
        p->owner[i][0] = '\0';
        if (p->sync) sem_post(&p->free_count);
    }
    unlock(p);
}

rt_res_state_t rt_pool_state(rt_pool_t *p, const char *id) {
    lock(p);
    int i = find(p, id);
    rt_res_state_t s = i >= 0 ? p->state[i] : RT_RES_DOWN;
    unlock(p);
    return s;
}

void rt_pool_to_json(rt_pool_t *p, char *out, size_t n) {
    size_t used = 0;
    lock(p);
    used += (size_t)snprintf(out, n, "{");
    for (int i = 0; i < p->n && used < n; i++) {
        const char *v = p->state[i] == RT_RES_FREE ? "FREE"
                      : p->state[i] == RT_RES_DOWN ? "DOWN" : p->owner[i];
        used += (size_t)snprintf(out + used, n - used, "%s\"%s\":\"%s\"",
                                 i ? "," : "", p->ids[i], v);
    }
    if (used < n) snprintf(out + used, n - used, "}");
    unlock(p);
}
