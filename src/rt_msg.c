#include "rt_msg.h"
#include "rt_log.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Find the value of `key` at the top level of a JSON object.
 * Skips strings and nested objects, so a "type" inside the payload never
 * matches the top-level "type". Returns a pointer to the value, or NULL. */
static const char *json_find(const char *j, const char *key) {
    size_t kl = strlen(key);
    int depth = 0, in_str = 0;
    for (const char *p = j; *p; p++) {
        char c = *p;
        if (in_str) {
            if (c == '\\' && p[1]) { p++; continue; }
            if (c == '"') in_str = 0;
            continue;
        }
        if (c == '{' || c == '[') { depth++; continue; }
        if (c == '}' || c == ']') { depth--; continue; }
        if (c == '"') {
            if (depth == 1 && strncmp(p + 1, key, kl) == 0 && p[1 + kl] == '"') {
                const char *q = p + 2 + kl;
                while (isspace((unsigned char)*q)) q++;
                if (*q == ':') {
                    q++;
                    while (isspace((unsigned char)*q)) q++;
                    return q;
                }
            }
            in_str = 1;
        }
    }
    return NULL;
}

int json_get_num(const char *json, const char *key, double *out) {
    const char *v = json_find(json, key);
    if (!v) return -1;
    char *end;
    double d = strtod(v, &end);
    if (end == v) return -1;
    *out = d;
    return 0;
}

int json_get_str(const char *json, const char *key, char *out, size_t n) {
    const char *v = json_find(json, key);
    if (!v || *v != '"' || n == 0) return -1;
    size_t i = 0;
    for (v++; *v && *v != '"'; v++) {
        if (*v == '\\' && v[1]) v++;
        if (i + 1 < n) out[i++] = *v;
    }
    out[i] = '\0';
    return 0;
}

/* Copy the raw object value of `key` (e.g. the payload). */
static int json_get_obj(const char *json, const char *key, char *out, size_t n) {
    const char *v = json_find(json, key);
    if (!v || *v != '{') return -1;
    int depth = 0, in_str = 0;
    const char *p = v;
    for (; *p; p++) {
        if (in_str) {
            if (*p == '\\' && p[1]) { p++; continue; }
            if (*p == '"') in_str = 0;
            continue;
        }
        if (*p == '"') in_str = 1;
        else if (*p == '{') depth++;
        else if (*p == '}' && --depth == 0) break;
    }
    size_t len = (size_t)(p - v) + 1;
    if (!*p || len >= n) return -1;
    memcpy(out, v, len);
    out[len] = '\0';
    return 0;
}

int rt_msg_encode(const rt_msg_t *m, char *buf, size_t n) {
    int len = snprintf(buf, n,
        "{\"id\":%llu,\"type\":\"%s\",\"origin\":\"%s\",\"dest\":\"%s\","
        "\"ts\":%lld,\"payload\":%s}\n",
        (unsigned long long)m->id, m->type, m->origin,
        m->dest[0] ? m->dest : "*", (long long)m->ts_us,
        m->payload[0] ? m->payload : "{}");
    return (len < 0 || (size_t)len >= n) ? -1 : len;
}

int rt_msg_decode(const char *line, rt_msg_t *m) {
    double d;
    memset(m, 0, sizeof *m);
    if (json_get_str(line, "type", m->type, sizeof m->type) < 0) return -1;
    if (json_get_num(line, "id", &d) == 0) m->id = (uint64_t)d;
    if (json_get_num(line, "ts", &d) == 0) m->ts_us = (int64_t)d;
    json_get_str(line, "origin", m->origin, sizeof m->origin);
    if (json_get_str(line, "dest", m->dest, sizeof m->dest) < 0) strcpy(m->dest, "*");
    if (json_get_obj(line, "payload", m->payload, sizeof m->payload) < 0)
        strcpy(m->payload, "{}");
    return 0;
}

int64_t rt_msg_latency_us(const rt_msg_t *m) {
    return rt_wall_us() - m->ts_us;
}
