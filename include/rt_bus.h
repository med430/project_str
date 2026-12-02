/* rt_bus.h — distributed communication (milestone 7).
 *
 * Star topology: every node opens ONE TCP connection to the broker.
 *   node --SUB FLIGHT_DELAY--> broker      (I want these events)
 *   node --FLIGHT_DELAY------> broker --> every subscriber (or `dest` only)
 *
 * A Python node does exactly the same thing with a plain socket, so C and
 * Python nodes are interchangeable.
 *
 * Handlers run on the bus receiver thread: keep them SHORT. Real work goes
 * into a sporadic task: the handler just calls rt_task_trigger(task, msg).
 */
#ifndef RT_BUS_H
#define RT_BUS_H

#include "rt_msg.h"

typedef void (*rt_handler_fn)(const rt_msg_t *msg, void *ctx);

int  rt_bus_connect(const char *host, int port, const char *node_name);
/* type "*" = receive everything (logger / frontend) */
int  rt_bus_subscribe(const char *type, rt_handler_fn fn, void *ctx);
/* dest NULL or "*" = broadcast to subscribers. payload = JSON object text.
 * Returns the message id, or -1 on error. Thread-safe. */
long rt_bus_publish(const char *type, const char *dest, const char *payload_json);
int  rt_bus_start(void);   /* start the receiver thread */
void rt_bus_close(void);

#endif
