#define _GNU_SOURCE
#include "rt_log.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <time.h>

static char            g_node[32] = "?";
static int64_t         g_t0;
static pthread_mutex_t g_mx = PTHREAD_MUTEX_INITIALIZER;

int64_t rt_now_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

int64_t rt_wall_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return (int64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

void rt_log_init(const char *node_name) {
    snprintf(g_node, sizeof g_node, "%s", node_name);
    g_t0 = rt_now_us();
}

void rt_log(const char *fmt, ...) {
    va_list ap;
    pthread_mutex_lock(&g_mx);
    printf("[%9.3f ms][%-8s] ", (rt_now_us() - g_t0) / 1000.0, g_node);
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    putchar('\n');
    fflush(stdout);
    pthread_mutex_unlock(&g_mx);
}
