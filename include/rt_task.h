/* rt_task.h — real-time tasks on POSIX threads (milestones 3, 5).
 *
 * PERIODIC : released every period_ms (clock_nanosleep, absolute time).
 * SPORADIC : released by an event: rt_task_trigger(task, msg) puts a job in
 *            the task's queue; the thread wakes up and runs it.
 *
 * For every job the framework measures:
 *   response time  = finish - release   (compared to deadline_ms)
 *   execution time = finish - start     (to check your wcet_ms estimate)
 * and counts deadline misses. rt_task_print_stats() prints the table for
 * the report.
 *
 * Priorities: SCHED_FIFO is used when the program runs with sudo; otherwise
 * it falls back to the normal scheduler and prints a warning.
 * Linux SCHED_FIFO = preemptive fixed priorities, so RM and DM run live.
 * EDF/LLF between tasks and the aperiodic servers are studied with the
 * simulator (rt_sched.h); EDF between jobs of one task is RT_QUEUE_EDF.
 */
#ifndef RT_TASK_H
#define RT_TASK_H

#include "rt_msg.h"

typedef enum { RT_PERIODIC, RT_SPORADIC } rt_kind_t;
typedef enum { RT_CRIT_LOW, RT_CRIT_MED, RT_CRIT_HIGH } rt_crit_t;

/* Order of the pending jobs of ONE sporadic task (milestone 6):
 *   FIFO    : arrival order (default)
 *   EDF     : earliest absolute deadline first (per-job deadlines, see _ex)
 *   URGENCY : highest urgency first (e.g. the AI's risk), then EDF        */
typedef enum { RT_QUEUE_FIFO, RT_QUEUE_EDF, RT_QUEUE_URGENCY } rt_queue_t;

/* Priorities BETWEEN tasks, computed from their parameters (milestone 5). */
typedef enum { RT_PRIO_MANUAL, RT_PRIO_RM, RT_PRIO_DM } rt_prio_policy_t;

typedef struct rt_task rt_task_t;

/* trigger = the event that released the job (NULL for periodic tasks) */
typedef void (*rt_task_fn)(rt_task_t *self, const rt_msg_t *trigger, void *ctx);

typedef struct {
    const char *name;
    rt_kind_t   kind;
    int         period_ms;    /* periodic: period. sporadic: min inter-arrival */
    int         deadline_ms;  /* relative deadline                             */
    int         wcet_ms;      /* estimated execution time C                     */
    rt_crit_t   crit;
    int         priority;     /* 1..99, higher = more urgent (SCHED_FIFO)      */
    rt_queue_t  queue;        /* sporadic only, default FIFO                    */
    rt_task_fn  fn;
    void       *ctx;
} rt_task_cfg_t;

rt_task_t *rt_task_create(const rt_task_cfg_t *cfg);
int        rt_task_trigger(rt_task_t *t, const rt_msg_t *msg); /* sporadic only */
/* deadline_ms <= 0 -> the task's deadline. urgency: used by RT_QUEUE_URGENCY. */
int        rt_task_trigger_ex(rt_task_t *t, const rt_msg_t *msg, int deadline_ms, double urgency);
/* Call after creating all tasks: RM = shorter period -> higher priority,
 * DM = shorter deadline -> higher priority (sporadic: period = min inter-arrival,
 * or the deadline if 0). Prints the resulting priority table. */
void       rt_task_apply_policy(rt_prio_policy_t policy);
void       rt_task_stop_all(void);
/* Keeps the node running for `seconds` (0 = forever), or until Ctrl+C or
 * `docker stop`. Then call rt_task_stop_all() and rt_task_print_stats(). */
void       rt_run(int seconds);
void       rt_task_print_stats(void);

#endif
