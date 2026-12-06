#define _GNU_SOURCE
#include "rt_table.h"
#include "events.h"
#include "rt_bus.h"
#include "rt_log.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct rt_table {
    const rt_entity_t *e;
    char              *rows;
    int                n, cap, owner;
    char               event[48];
    pthread_mutex_t    mx;
};

#define ROW(t, i) ((t)->rows + (size_t)(i) * (t)->e->size)

rt_table_t *rt_table_create(const rt_entity_t *e, int capacity) {
    rt_table_t *t = calloc(1, sizeof *t);
    t->e = e;
    t->cap = capacity;
    t->rows = calloc((size_t)capacity, e->size);
    rt_ent_event(e, t->event, sizeof t->event);
    pthread_mutex_init(&t->mx, NULL);
    return t;
}

static int find(rt_table_t *t, const char *key) {
    for (int i = 0; i < t->n; i++)
        if (strcmp(rt_ent_key(t->e, ROW(t, i)), key) == 0) return i;
    return -1;
}

int rt_table_load(rt_table_t *t, const char *path) {
    char *tmp = calloc((size_t)t->cap, t->e->size);
    int n = rt_load(path, t->e, tmp, t->cap);
    for (int i = 0; i < n; i++) rt_table_put(t, tmp + (size_t)i * t->e->size);
    free(tmp);
    return n;
}

int rt_table_get(rt_table_t *t, const char *key, void *out) {
    pthread_mutex_lock(&t->mx);
    int i = find(t, key);
    if (i >= 0) memcpy(out, ROW(t, i), t->e->size);
    pthread_mutex_unlock(&t->mx);
    return i >= 0 ? 0 : -1;
}

int rt_table_at(rt_table_t *t, int index, void *out) {
    pthread_mutex_lock(&t->mx);
    int ok = index >= 0 && index < t->n;
    if (ok) memcpy(out, ROW(t, index), t->e->size);
    pthread_mutex_unlock(&t->mx);
    return ok ? 0 : -1;
}

int rt_table_count(rt_table_t *t) {
    pthread_mutex_lock(&t->mx);
    int n = t->n;
    pthread_mutex_unlock(&t->mx);
    return n;
}

int rt_table_put(rt_table_t *t, const void *obj) {
    int rc = 0;
    pthread_mutex_lock(&t->mx);
    int i = find(t, rt_ent_key(t->e, obj));
    if (i < 0 && t->n < t->cap) i = t->n++;
    if (i >= 0) memcpy(ROW(t, i), obj, t->e->size);
    else rc = -1;
    pthread_mutex_unlock(&t->mx);
    return rc;
}

static void publish(rt_table_t *t, const void *obj, const char *dest) {
    char json[RT_PAYLOAD_LEN];
    if (rt_ent_to_json(t->e, obj, json, sizeof json) > 0) rt_bus_publish(t->event, dest, json);
}

int rt_table_update(rt_table_t *t, const void *obj) {
    if (!t->owner) {
        rt_log("refused: this node does not own '%s' (only the owner may change it)", t->e->name);
        return -1;
    }
    if (rt_table_put(t, obj) < 0) return -1;
    publish(t, obj, "*");
    return 0;
}

/* owner side: someone asks for all the rows */
static void on_snapshot_request(const rt_msg_t *m, void *ctx) {
    rt_table_t *t = ctx;
    char entity[32];
    if (json_get_str(m->payload, "entity", entity, sizeof entity) < 0 || strcmp(entity, t->e->name)) return;
    char *copy = malloc((size_t)t->cap * t->e->size);
    pthread_mutex_lock(&t->mx);
    int n = t->n;
    memcpy(copy, t->rows, (size_t)n * t->e->size);
    pthread_mutex_unlock(&t->mx);
    for (int i = 0; i < n; i++) publish(t, copy + (size_t)i * t->e->size, m->origin);
    free(copy);
    rt_log("snapshot of %d %s sent to %s", n, t->e->name, m->origin);
}

/* replica side: apply an update (partial updates keep the other fields) */
static void on_update(const rt_msg_t *m, void *ctx) {
    rt_table_t *t = ctx;
    char *obj = calloc(1, t->e->size);
    char key[64] = "";
    json_get_str(m->payload, t->e->fields[0].name, key, sizeof key);
    if (key[0]) {
        rt_table_get(t, key, obj);           /* start from what we have */
        rt_ent_from_json(t->e, m->payload, obj);
        rt_table_put(t, obj);
    }
    free(obj);
}

void rt_table_own(rt_table_t *t) {
    t->owner = 1;
    rt_bus_subscribe(EV_SNAPSHOT_REQUEST, on_snapshot_request, t);
    /* announce everything once: replicas that started BEFORE us get the data */
    char *obj = malloc(t->e->size);
    for (int i = 0; rt_table_at(t, i, obj) == 0; i++) publish(t, obj, "*");
    free(obj);
}

void rt_table_replicate(rt_table_t *t) {
    char payload[64];
    rt_bus_subscribe(t->event, on_update, t);
    snprintf(payload, sizeof payload, "{\"entity\":\"%s\"}", t->e->name);
    rt_bus_publish(EV_SNAPSHOT_REQUEST, "*", payload);
}

void rt_table_print(rt_table_t *t) {
    char *obj = malloc(t->e->size);
    for (int i = 0; rt_table_at(t, i, obj) == 0; i++) rt_ent_print(t->e, obj);
    free(obj);
}
