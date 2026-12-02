/* race_demo.c — milestone 4: show the race, then show the fix.
 *
 * Usage: ./build/race_demo [rounds]
 *
 * Each round: gates G15 and G18 are free, TU701 and TU702 request a gate at
 * the SAME instant (barrier). Without synchronization both can pick G15.
 */
#define _GNU_SOURCE
#include "rt_log.h"
#include "rt_resource.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { rt_pool_t *pool; const char *flight; char got[16]; pthread_barrier_t *bar; } arg_t;

static void *requester(void *a_) {
    arg_t *a = a_;
    pthread_barrier_wait(a->bar);   /* start together */
    if (rt_pool_acquire(a->pool, a->flight, a->got, sizeof a->got, 100) < 0) strcpy(a->got, "NONE");
    return NULL;
}

static int run(int synchronized, int rounds) {
    static const char *const ids[] = { "G15", "G18" };
    int conflicts = 0;
    for (int r = 0; r < rounds; r++) {
        rt_pool_t *pool = rt_pool_create("gates", ids, 2, synchronized);
        pthread_barrier_t bar;
        pthread_barrier_init(&bar, NULL, 2);
        arg_t a = { pool, "TU701", "", &bar }, b = { pool, "TU702", "", &bar };
        pthread_t ta, tb;
        pthread_create(&ta, NULL, requester, &a);
        pthread_create(&tb, NULL, requester, &b);
        pthread_join(ta, NULL);
        pthread_join(tb, NULL);
        if (strcmp(a.got, b.got) == 0) {
            conflicts++;
            if (conflicts == 1) rt_log("  example conflict: TU701=%s TU702=%s", a.got, b.got);
        }
        pthread_barrier_destroy(&bar);   /* (pool leaked on purpose: tiny demo) */
    }
    return conflicts;
}

int main(int argc, char **argv) {
    int rounds = argc > 1 ? atoi(argv[1]) : 200;
    rt_log_init("race");
    rt_log("WITHOUT synchronization (%d rounds)...", rounds);
    int bad = run(0, rounds);
    rt_log("  -> %d/%d rounds gave the SAME gate to two flights", bad, rounds);
    rt_log("WITH semaphore + mutex (%d rounds)...", rounds);
    int good = run(1, rounds);
    rt_log("  -> %d/%d conflicts", good, rounds);
    return 0;
}
