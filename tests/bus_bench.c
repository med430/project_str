/* bus_bench.c — milestone 7: message load and communication time.
 *
 *   ./build/bus_bench echo HOST PORT                    send every LOAD_PING back
 *   ./build/bus_bench ping HOST PORT [RATES] [SECONDS]  measure
 *
 * "ping" sends LOAD_PING messages to the node called "echo" at each rate
 * (messages per second, default 10,100,1000,10000) for SECONDS (default 3).
 * "echo" answers each one with a LOAD_PONG carrying the same payload, so the
 * path is ping -> broker -> echo -> broker -> ping.
 *
 * The round trip is measured with the ping node's OWN clock (t0 is in the
 * payload), so it is correct even on 2 PCs whose clocks disagree.
 * One-way time ~= RTT / 2.  run_bench.sh starts everything (str bench).
 */
#define _GNU_SOURCE
#include "rt_bus.h"
#include "rt_log.h"
#include "rt_msg.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define MAX_SAMPLES 200000
#define MAX_RATES   16

static pthread_mutex_t g_mx = PTHREAD_MUTEX_INITIALIZER;
static int64_t        *g_rtt;          /* round-trip times of the current run (µs) */
static int             g_n;            /* how many arrived                         */
static int             g_run = -1;     /* answers from an older run are ignored    */

/* ---- echo node: the handler sends the message straight back --------------- */
static void on_ping(const rt_msg_t *m, void *ctx) {
    (void)ctx;
    rt_bus_publish("LOAD_PONG", m->origin, m->payload);
}

/* ---- ping node: one answer = one round-trip sample ------------------------- */
static void on_pong(const rt_msg_t *m, void *ctx) {
    (void)ctx;
    double run = -1, t0 = 0;
    json_get_num(m->payload, "run", &run);
    json_get_num(m->payload, "t0", &t0);
    int64_t rtt = rt_now_us() - (int64_t)t0;
    pthread_mutex_lock(&g_mx);
    if ((int)run == g_run && g_n < MAX_SAMPLES) g_rtt[g_n++] = rtt;
    pthread_mutex_unlock(&g_mx);
}

static int cmp_i64(const void *a, const void *b) {
    int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
    return (x > y) - (x < y);
}

/* sleep until t + step: absolute times, so the rate doesn't drift */
static void next_tick(struct timespec *t, long step_ns) {
    t->tv_nsec += step_ns;
    while (t->tv_nsec >= 1000000000L) { t->tv_nsec -= 1000000000L; t->tv_sec++; }
    clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, t, NULL);
}

static void one_run(int run, int rate, int seconds) {
    int total = rate * seconds;
    if (total > MAX_SAMPLES) total = MAX_SAMPLES;
    long step_ns = 1000000000L / rate;
    char payload[96];

    pthread_mutex_lock(&g_mx);
    g_run = run;
    g_n = 0;
    pthread_mutex_unlock(&g_mx);

    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    int64_t start = rt_now_us();
    for (int seq = 0; seq < total; seq++) {
        snprintf(payload, sizeof payload, "{\"run\":%d,\"seq\":%d,\"t0\":%lld}",
                 run, seq, (long long)rt_now_us());
        if (rt_bus_publish("LOAD_PING", "echo", payload) < 0) {
            printf("broker connection lost\n");
            exit(1);
        }
        next_tick(&t, step_ns);
    }
    double sent_s = (rt_now_us() - start) / 1e6;

    /* wait for the last answers: up to 2 s */
    for (int i = 0; i < 200; i++) {
        pthread_mutex_lock(&g_mx);
        int done = g_n >= total;
        pthread_mutex_unlock(&g_mx);
        if (done) break;
        usleep(10 * 1000);
    }

    pthread_mutex_lock(&g_mx);
    int n = g_n;
    g_run = -1;                                 /* late answers are now ignored */
    pthread_mutex_unlock(&g_mx);

    if (n == 0) {
        printf("%7d %7d %7d %7d %9.0f        -        -        -        -\n",
               rate, total, 0, total, total / sent_s);
        return;
    }
    qsort(g_rtt, (size_t)n, sizeof g_rtt[0], cmp_i64);
    double sum = 0;
    for (int i = 0; i < n; i++) sum += (double)g_rtt[i];
    printf("%7d %7d %7d %7d %9.0f %8.0f %8lld %8lld %8lld\n",
           rate, total, n, total - n, total / sent_s, sum / n,
           (long long)g_rtt[n / 2], (long long)g_rtt[(n * 99) / 100], (long long)g_rtt[n - 1]);
}

static int ping_main(const char *rates_s, int seconds) {
    int rates[MAX_RATES], nr = 0;
    char buf[128];
    snprintf(buf, sizeof buf, "%s", rates_s);
    for (char *tok = strtok(buf, ","); tok && nr < MAX_RATES; tok = strtok(NULL, ","))
        if (atoi(tok) > 0) rates[nr++] = atoi(tok);

    g_rtt = malloc(MAX_SAMPLES * sizeof g_rtt[0]);
    if (!g_rtt || nr == 0) return 1;
    usleep(300 * 1000);                          /* let the echo node subscribe */

    printf("\nRound trip ping -> broker -> echo -> broker -> ping, %d s per rate (times in µs)\n\n",
           seconds);
    printf("%7s %7s %7s %7s %9s %8s %8s %8s %8s\n",
           "rate/s", "sent", "back", "lost", "real/s", "avg", "p50", "p99", "max");
    for (int r = 0; r < nr; r++) one_run(r, rates[r], seconds);
    printf("\nOne-way time ~= RTT / 2. \"real/s\" is the rate actually sent;\n"
           "below the asked rate means the sender itself couldn't keep up.\n");
    free(g_rtt);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 4 || (strcmp(argv[1], "echo") && strcmp(argv[1], "ping"))) {
        fprintf(stderr, "usage: %s echo HOST PORT\n"
                        "       %s ping HOST PORT [RATES e.g. 10,100,1000] [SECONDS]\n",
                argv[0], argv[0]);
        return 2;
    }
    int echo = strcmp(argv[1], "echo") == 0;
    rt_log_init(echo ? "echo" : "ping");
    if (rt_bus_connect(argv[2], atoi(argv[3]), echo ? "echo" : "ping") < 0) return 1;
    rt_bus_subscribe(echo ? "LOAD_PING" : "LOAD_PONG", echo ? on_ping : on_pong, NULL);
    rt_bus_start();

    if (echo) {
        rt_log("answering LOAD_PING (Ctrl+C to stop)");
        for (;;) pause();
    }
    int rc = ping_main(argc > 4 ? argv[4] : "10,100,1000,10000", argc > 5 ? atoi(argv[5]) : 3);
    rt_bus_close();
    return rc;
}
