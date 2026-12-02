#define _GNU_SOURCE
#include "rt_bus.h"
#include "rt_log.h"

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define RT_MAX_SUBS 32

typedef struct {
    char          type[RT_TYPE_LEN];
    rt_handler_fn fn;
    void         *ctx;
} sub_t;

static int             g_fd = -1;
static char            g_name[RT_NAME_LEN];
static pthread_mutex_t g_send_mx = PTHREAD_MUTEX_INITIALIZER;
static uint64_t        g_next_id = 1;
static sub_t           g_subs[RT_MAX_SUBS];
static int             g_nsubs;
static pthread_t       g_rx;
static volatile int    g_running;

static int send_all(const char *buf, int len) {
    int sent = 0;
    while (sent < len) {
        ssize_t k = send(g_fd, buf + sent, (size_t)(len - sent), MSG_NOSIGNAL);
        if (k <= 0) return -1;
        sent += (int)k;
    }
    return 0;
}

long rt_bus_publish(const char *type, const char *dest, const char *payload_json) {
    rt_msg_t m;
    char line[RT_LINE_LEN];
    memset(&m, 0, sizeof m);
    snprintf(m.type, sizeof m.type, "%s", type);
    snprintf(m.origin, sizeof m.origin, "%s", g_name);
    snprintf(m.dest, sizeof m.dest, "%s", dest ? dest : "*");
    snprintf(m.payload, sizeof m.payload, "%s", payload_json ? payload_json : "{}");

    pthread_mutex_lock(&g_send_mx);          /* many threads may publish */
    m.id = g_next_id++;
    m.ts_us = rt_wall_us();
    int len = rt_msg_encode(&m, line, sizeof line);
    int rc = (len < 0) ? -1 : send_all(line, len);
    pthread_mutex_unlock(&g_send_mx);
    return rc < 0 ? -1 : (long)m.id;
}

int rt_bus_connect(const char *host, int port, const char *node_name) {
    struct addrinfo hints = {0}, *res;
    char port_s[16];
    snprintf(port_s, sizeof port_s, "%d", port);
    snprintf(g_name, sizeof g_name, "%s", node_name);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, port_s, &hints, &res) != 0) return -1;

    for (int attempt = 0; attempt < 50; attempt++) {   /* broker may start late */
        g_fd = socket(AF_INET, SOCK_STREAM, 0);
        if (connect(g_fd, res->ai_addr, res->ai_addrlen) == 0) break;
        close(g_fd);
        g_fd = -1;
        usleep(100 * 1000);
    }
    freeaddrinfo(res);
    if (g_fd < 0) { rt_log("cannot reach broker %s:%d", host, port); return -1; }

    int one = 1;   /* no Nagle buffering: small messages leave immediately */
    setsockopt(g_fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    rt_log("connected to broker %s:%d", host, port);
    return rt_bus_publish("HELLO", "broker", "{}") < 0 ? -1 : 0;
}

int rt_bus_subscribe(const char *type, rt_handler_fn fn, void *ctx) {
    char payload[64];
    if (g_nsubs >= RT_MAX_SUBS) return -1;
    snprintf(g_subs[g_nsubs].type, RT_TYPE_LEN, "%s", type);
    g_subs[g_nsubs].fn = fn;
    g_subs[g_nsubs].ctx = ctx;
    g_nsubs++;
    snprintf(payload, sizeof payload, "{\"topic\":\"%s\"}", type);
    return rt_bus_publish("SUB", "broker", payload) < 0 ? -1 : 0;
}

static void dispatch(const char *line) {
    rt_msg_t m;
    if (rt_msg_decode(line, &m) < 0) { rt_log("bad message: %s", line); return; }
    for (int i = 0; i < g_nsubs; i++)
        if (strcmp(g_subs[i].type, "*") == 0 || strcmp(g_subs[i].type, m.type) == 0)
            g_subs[i].fn(&m, g_subs[i].ctx);
}

static void *rx_main(void *arg) {
    (void)arg;
    char buf[RT_LINE_LEN * 4];
    size_t used = 0;
    while (g_running) {
        ssize_t k = recv(g_fd, buf + used, sizeof buf - used - 1, 0);
        if (k <= 0) { rt_log("broker connection closed"); break; }
        used += (size_t)k;
        buf[used] = '\0';
        char *start = buf, *nl;
        while ((nl = strchr(start, '\n'))) {   /* one JSON object per line */
            *nl = '\0';
            if (nl > start) dispatch(start);
            start = nl + 1;
        }
        used = strlen(start);
        memmove(buf, start, used);
        if (used >= sizeof buf - 1) used = 0;  /* drop an oversized line */
    }
    return NULL;
}

int rt_bus_start(void) {
    g_running = 1;
    return pthread_create(&g_rx, NULL, rx_main, NULL);
}

void rt_bus_close(void) {
    g_running = 0;
    if (g_fd >= 0) { shutdown(g_fd, SHUT_RDWR); close(g_fd); }
    pthread_join(g_rx, NULL);
}
