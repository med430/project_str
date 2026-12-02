/* rt_log.h — time utilities + timestamped, thread-safe logging.
 * Every node prints the same format, so all terminals together give the
 * event timeline the project asks for (milestone 8). */
#ifndef RT_LOG_H
#define RT_LOG_H

#include <stdint.h>

int64_t rt_now_us(void);   /* monotonic clock (µs) — use for durations/deadlines */
int64_t rt_wall_us(void);  /* epoch clock (µs) — use for message timestamps     */

void rt_log_init(const char *node_name);
void rt_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

#endif
