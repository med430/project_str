/* rt_msg.h — the ONE message format every node speaks (C or Python).
 *
 * On the wire: one JSON object per line ("\n"-terminated):
 *   {"id":7,"type":"FLIGHT_DELAY","origin":"flight","dest":"*",
 *    "ts":1764700000123456,"payload":{"flight":"TU701","delay_min":20}}
 *
 *   id      : per-node counter
 *   type    : event type (the topic subscribers listen to)
 *   origin  : name of the sending node
 *   dest    : a node name, or "*" = everyone subscribed to `type`
 *   ts      : send time, epoch µs (used to measure communication latency)
 *   payload : free JSON object, defined per event type (see EVENTS.md later)
 */
#ifndef RT_MSG_H
#define RT_MSG_H

#include <stddef.h>
#include <stdint.h>

#define RT_TYPE_LEN    32
#define RT_NAME_LEN    32
#define RT_PAYLOAD_LEN 1024
#define RT_LINE_LEN    (RT_PAYLOAD_LEN + 256)

typedef struct {
    uint64_t id;
    char     type[RT_TYPE_LEN];
    char     origin[RT_NAME_LEN];
    char     dest[RT_NAME_LEN];
    int64_t  ts_us;
    char     payload[RT_PAYLOAD_LEN]; /* raw JSON object text */
} rt_msg_t;

/* Encode to a "\n"-terminated line. Returns length, or -1 if too long. */
int rt_msg_encode(const rt_msg_t *m, char *buf, size_t n);
/* Decode one line. Returns 0 on success, -1 on malformed input. */
int rt_msg_decode(const char *line, rt_msg_t *m);
/* Communication latency: now - send timestamp (µs). */
int64_t rt_msg_latency_us(const rt_msg_t *m);

/* Tiny payload readers (top-level keys only). Return 0 if found, -1 otherwise. */
int json_get_num(const char *json, const char *key, double *out);
int json_get_str(const char *json, const char *key, char *out, size_t n);

#endif
