/* broker.c — central message router (star topology).
 *
 * Usage: ./build/broker [port]        (default 5000)
 *
 * Protocol (one JSON line per message, see rt_msg.h):
 *   HELLO            -> registers the client under its "origin" name
 *   SUB {"topic":T}  -> client receives every message of type T ("*" = all)
 *   anything else    -> forwarded unchanged:
 *                         dest == "*"  : to every subscriber of its type
 *                         dest == name : only to that node
 * The broker log is the global timeline of the scenario.
 */
#define _GNU_SOURCE
#include "rt_log.h"
#include "rt_msg.h"

#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define MAX_CLIENTS 32
#define MAX_TOPICS  16

typedef struct {
    int    fd;
    char   name[RT_NAME_LEN];
    char   topics[MAX_TOPICS][RT_TYPE_LEN];
    int    ntopics;
    char   buf[RT_LINE_LEN * 4];
    size_t used;
} client_t;

static client_t g_cl[MAX_CLIENTS];
static long     g_forwarded;

static int wants(const client_t *c, const char *type) {
    for (int i = 0; i < c->ntopics; i++)
        if (strcmp(c->topics[i], "*") == 0 || strcmp(c->topics[i], type) == 0) return 1;
    return 0;
}

/* "*" subscribers (frontend, logger) also see directed messages */
static int wants_all_only(const client_t *c) {
    for (int i = 0; i < c->ntopics; i++)
        if (strcmp(c->topics[i], "*") == 0) return 1;
    return 0;
}

static void send_line(client_t *c, const char *line) {
    size_t len = strlen(line);
    if (send(c->fd, line, len, MSG_NOSIGNAL) < 0 ||
        send(c->fd, "\n", 1, MSG_NOSIGNAL) < 0)
        rt_log("send to %s failed", c->name);
}

static void handle_line(client_t *from, const char *line) {
    rt_msg_t m;
    if (rt_msg_decode(line, &m) < 0) { rt_log("bad line from fd %d", from->fd); return; }

    if (strcmp(m.type, "HELLO") == 0) {
        snprintf(from->name, sizeof from->name, "%s", m.origin);
        rt_log("node '%s' joined", from->name);
        return;
    }
    if (strcmp(m.type, "SUB") == 0) {
        char topic[RT_TYPE_LEN];
        if (json_get_str(m.payload, "topic", topic, sizeof topic) == 0 && from->ntopics < MAX_TOPICS) {
            snprintf(from->topics[from->ntopics++], RT_TYPE_LEN, "%s", topic);
            rt_log("'%s' subscribed to %s", from->name, topic);
        }
        return;
    }

    int targets = 0;
    int broadcast = m.dest[0] == '\0' || strcmp(m.dest, "*") == 0;
    for (int i = 0; i < MAX_CLIENTS; i++) {
        client_t *c = &g_cl[i];
        if (c->fd < 0 || c == from) continue;
        if (broadcast ? wants(c, m.type)
                      : (strcmp(c->name, m.dest) == 0 || wants_all_only(c))) {
            send_line(c, line);
            targets++;
        }
    }
    g_forwarded++;
    rt_log("%-14s %s -> %s (%d node%s) %s", m.type, m.origin, broadcast ? "*" : m.dest,
           targets, targets == 1 ? "" : "s", m.payload);
}

int main(int argc, char **argv) {
    int port = argc > 1 ? atoi(argv[1]) : 5000;
    signal(SIGPIPE, SIG_IGN);
    rt_log_init("broker");
    for (int i = 0; i < MAX_CLIENTS; i++) g_cl[i].fd = -1;

    int lfd = socket(AF_INET, SOCK_STREAM, 0), one = 1;
    setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in addr = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port),
                                .sin_addr.s_addr = htonl(INADDR_ANY) };
    if (bind(lfd, (struct sockaddr *)&addr, sizeof addr) < 0 || listen(lfd, 16) < 0) {
        perror("broker bind/listen");
        return 1;
    }
    rt_log("listening on port %d", port);

    for (;;) {
        struct pollfd pfd[MAX_CLIENTS + 1];
        int map[MAX_CLIENTS + 1], n = 0;
        pfd[n].fd = lfd; pfd[n].events = POLLIN; map[n++] = -1;
        for (int i = 0; i < MAX_CLIENTS; i++)
            if (g_cl[i].fd >= 0) { pfd[n].fd = g_cl[i].fd; pfd[n].events = POLLIN; map[n++] = i; }

        if (poll(pfd, (nfds_t)n, -1) < 0) continue;

        if (pfd[0].revents & POLLIN) {                     /* new node */
            int cfd = accept(lfd, NULL, NULL);
            setsockopt(cfd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
            int slot = -1;
            for (int i = 0; i < MAX_CLIENTS; i++) if (g_cl[i].fd < 0) { slot = i; break; }
            if (slot < 0) close(cfd);
            else { memset(&g_cl[slot], 0, sizeof g_cl[slot]); g_cl[slot].fd = cfd; strcpy(g_cl[slot].name, "?"); }
        }

        for (int k = 1; k < n; k++) {
            if (!(pfd[k].revents & (POLLIN | POLLHUP | POLLERR))) continue;
            client_t *c = &g_cl[map[k]];
            ssize_t r = recv(c->fd, c->buf + c->used, sizeof c->buf - c->used - 1, 0);
            if (r <= 0) {
                rt_log("node '%s' left", c->name);
                close(c->fd);
                c->fd = -1;
                continue;
            }
            c->used += (size_t)r;
            c->buf[c->used] = '\0';
            char *start = c->buf, *nl;
            while ((nl = strchr(start, '\n'))) {
                *nl = '\0';
                if (nl > start) handle_line(c, start);
                start = nl + 1;
            }
            c->used = strlen(start);
            memmove(c->buf, start, c->used);
            if (c->used >= sizeof c->buf - 1) c->used = 0;
        }
    }
}
