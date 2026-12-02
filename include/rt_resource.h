/* rt_resource.h — shared resource pools (milestone 4).
 *
 * A pool = N identical resources (gates G12/G15/G18, 5 buses, ...).
 *   - a COUNTING semaphore = number of free resources (wait if none)
 *   - a MUTEX              = critical section around "find a free one + mark it"
 *
 * synchronized = 0 removes both, on purpose, to reproduce the race
 * "two threads reserve the same gate" (see tests/race_demo.c).
 */
#ifndef RT_RESOURCE_H
#define RT_RESOURCE_H

#include <stddef.h>

#include "rt_sync.h"

typedef struct rt_pool rt_pool_t;

typedef enum { RT_RES_FREE, RT_RES_BUSY, RT_RES_DOWN } rt_res_state_t;

rt_pool_t *rt_pool_create(const char *name, const char *const *ids, int n, int synchronized);

/* Reserve any free resource for `owner`; id written to out_id.
 * Blocks up to timeout_ms. Returns 0, or -1 if none available in time. */
int  rt_pool_acquire(rt_pool_t *p, const char *owner, char *out_id, size_t n, int timeout_ms);
/* Reserve one specific resource (e.g. initial gate). 0 or -1 if not free. */
int  rt_pool_take(rt_pool_t *p, const char *id, const char *owner);
void rt_pool_release(rt_pool_t *p, const char *id);

/* Protocol of the pool's internal mutex (call right after create). */
int  rt_pool_set_protocol(rt_pool_t *p, rt_proto_t proto, int ceiling_prio);

void rt_pool_set_down(rt_pool_t *p, const char *id);  /* "G12 unavailable" */
void rt_pool_set_up(rt_pool_t *p, const char *id);
rt_res_state_t rt_pool_state(rt_pool_t *p, const char *id);

/* JSON snapshot, e.g. {"G12":"DOWN","G15":"TU701","G18":"FREE"} */
void rt_pool_to_json(rt_pool_t *p, char *out, size_t n);

#endif
