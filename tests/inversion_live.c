/* inversion_live.c — priority inversion on REAL threads, with and without PIP/PCP.
 *
 * Usage: sudo ./build/inversion_live      (SCHED_FIFO needs root)
 *
 * Everything runs on CPU 0 so the threads really compete:
 *   t=0 ms  L (prio 10) locks the mutex, works 30 ms inside it
 *   t=5 ms  H (prio 30) wants the same mutex -> blocked by L
 *   t=6 ms  M (prio 20) computes 60 ms, never touches the mutex
 * No protocol: M preempts L, so H also waits for M (inversion, ~85 ms).
 * PIP / PCP  : L runs at H's priority, M can't cut in (H waits ~25 ms).
 * Same scenario as sched/examples/inversion.txt in the simulator.
 */
#define _GNU_SOURCE
#include "rt_log.h"
#include "rt_sync.h"

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <time.h>
#include <stdio.h>
#include <unistd.h>

enum { PRIO_L = 10, PRIO_M = 20, PRIO_H = 30, PRIO_MAIN = 80 };

static pthread_mutex_t g_m;
static int64_t g_t0, g_h_release, g_h_locked, g_h_done, g_m_done, g_l_done;

/* Busy work measured in CPU time of THIS thread: time spent preempted does
 * not count, exactly like a real computation of `ms` milliseconds. */
static int64_t cpu_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return (int64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

static void spin_ms(int ms) {
    int64_t end = cpu_us() + (int64_t)ms * 1000;
    while (cpu_us() < end) { }
}

static void *task_l(void *a) { (void)a; pthread_mutex_lock(&g_m); spin_ms(30); pthread_mutex_unlock(&g_m); g_l_done = rt_now_us(); return NULL; }
static void *task_m(void *a) { (void)a; spin_ms(60); g_m_done = rt_now_us(); return NULL; }
static void *task_h(void *a) {
    (void)a;
    g_h_release = rt_now_us();
    pthread_mutex_lock(&g_m);
    g_h_locked = rt_now_us();
    spin_ms(2);
    pthread_mutex_unlock(&g_m);
    g_h_done = rt_now_us();
    return NULL;
}

static pthread_t start(void *(*fn)(void *), int prio) {
    pthread_t th;
    pthread_attr_t attr;
    struct sched_param sp = { .sched_priority = prio };
    pthread_attr_init(&attr);
    pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&attr, SCHED_FIFO);
    pthread_attr_setschedparam(&attr, &sp);
    pthread_create(&th, &attr, fn, NULL);
    pthread_attr_destroy(&attr);
    return th;
}

static void run(rt_proto_t proto) {
    rt_mutex_init(&g_m, proto, PRIO_H);       /* ceiling = H, the highest user */
    g_t0 = rt_now_us();
    pthread_t l = start(task_l, PRIO_L);
    usleep(5000);
    pthread_t h = start(task_h, PRIO_H);
    usleep(1000);
    pthread_t m = start(task_m, PRIO_M);
    pthread_join(l, NULL); pthread_join(h, NULL); pthread_join(m, NULL);
    pthread_mutex_destroy(&g_m);

    double wait = (g_h_locked - g_h_release) / 1000.0;
    rt_log("%-4s | H waited %6.1f ms for the mutex | finished: H %5.1f  M %5.1f  L %5.1f ms",
           rt_proto_name(proto), wait, (g_h_done - g_t0) / 1000.0,
           (g_m_done - g_t0) / 1000.0, (g_l_done - g_t0) / 1000.0);
}

int main(void) {
    rt_log_init("inversion");
    cpu_set_t one;
    CPU_ZERO(&one);
    CPU_SET(0, &one);
    sched_setaffinity(0, sizeof one, &one);   /* all threads on CPU 0 */

    struct sched_param sp = { .sched_priority = PRIO_MAIN };
    if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp) == EPERM) {
        rt_log("needs real-time privileges: run with sudo");
        return 0;
    }
    rt_log("L locks at 0 ms (30 ms inside), H wants it at 5 ms, M computes 60 ms from 6 ms");
    run(RT_PROTO_NONE);
    run(RT_PROTO_PIP);
    run(RT_PROTO_PCP);
    return 0;
}
