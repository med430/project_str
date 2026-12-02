#define _GNU_SOURCE
#include "rt_sync.h"

int rt_mutex_init(pthread_mutex_t *m, rt_proto_t proto, int ceiling_prio) {
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a);
    if (proto == RT_PROTO_PIP) {
        pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_INHERIT);
    } else if (proto == RT_PROTO_PCP) {
        pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_PROTECT);
        pthread_mutexattr_setprioceiling(&a, ceiling_prio);
    }
    int rc = pthread_mutex_init(m, &a);
    pthread_mutexattr_destroy(&a);
    return rc;
}

const char *rt_proto_name(rt_proto_t p) {
    return p == RT_PROTO_PIP ? "PIP" : p == RT_PROTO_PCP ? "PCP" : "none";
}
