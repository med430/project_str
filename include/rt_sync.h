/* rt_sync.h — mutexes with a priority-inversion protocol (live, on real threads).
 *
 *   RT_PROTO_NONE : plain mutex -> priority inversion can happen
 *   RT_PROTO_PIP  : priority inheritance (PTHREAD_PRIO_INHERIT): the holder runs
 *                   at the priority of the most urgent thread waiting for it
 *   RT_PROTO_PCP  : priority ceiling (PTHREAD_PRIO_PROTECT): the holder runs at
 *                   the ceiling as soon as it locks. POSIX implements the
 *                   "immediate ceiling" variant (ICPP/HLP) of the course's PCP:
 *                   same guarantees (blocked at most once, no deadlock), simpler.
 *
 * The protocols only matter under SCHED_FIFO (run with sudo), on one CPU.
 * The full theory (including the original PCP) is in the simulator: rt_sched.h.
 * Note: POSIX semaphores have NO priority inheritance; protect shared state with
 * these mutexes when priorities matter.
 */
#ifndef RT_SYNC_H
#define RT_SYNC_H

#include <pthread.h>

typedef enum { RT_PROTO_NONE, RT_PROTO_PIP, RT_PROTO_PCP } rt_proto_t;

/* ceiling_prio: highest SCHED_FIFO priority of the threads using it (PCP only) */
int rt_mutex_init(pthread_mutex_t *m, rt_proto_t proto, int ceiling_prio);
const char *rt_proto_name(rt_proto_t p);

#endif
