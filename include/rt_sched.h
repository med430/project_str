/* rt_sched.h — scheduling simulator (milestones 5, 6 + course chapters 6–7).
 *
 * Simulates a task set tick by tick on ONE processor and gives:
 *   - the Gantt chart (who runs at each instant),
 *   - response times and deadline misses per task,
 *   - the schedulability tests (U, Liu & Layland, response-time analysis, EDF).
 *
 * Policies : FIFO, SJF (non-preemptive), RR (quantum), RM, DM, FP (your own
 *            fixed priorities, 1 = highest), EDF, LLF (preemptive).
 * Servers  : background, polling, deferrable, sporadic (aperiodic tasks).
 * Resources: critical sections + protocol NONE (priority inversion visible),
 *            PIP (priority inheritance), PCP (priority ceiling).
 *
 * Time is in integer "ticks" (choose your unit: 1 tick = 1 ms, for example).
 * Command-line tool: build/schedsim (see sched/examples/).
 */
#ifndef RT_SCHED_H
#define RT_SCHED_H

#define SIM_MAX_TASKS 16
#define SIM_MAX_CS    4
#define SIM_MAX_RES   8
#define SIM_MAX_TIME  2000
#define SIM_MAX_MISS  32

typedef enum { SIM_RM, SIM_DM, SIM_FP, SIM_EDF, SIM_LLF, SIM_FIFO, SIM_SJF, SIM_RR } sim_policy_t;
typedef enum { SIM_PROTO_NONE, SIM_PROTO_PIP, SIM_PROTO_PCP } sim_proto_t;
typedef enum { SIM_SRV_NONE, SIM_SRV_BACKGROUND, SIM_SRV_POLLING,
               SIM_SRV_DEFERRABLE, SIM_SRV_SPORADIC } sim_server_t;

/* Critical section: after `start` ticks of execution, lock `res` for `len` ticks. */
typedef struct { int res, start, len; } sim_cs_t;

typedef struct {
    char     name[16];
    int      C;          /* execution time                                   */
    int      T;          /* period; 0 = aperiodic (one job released at O)    */
    int      D;          /* relative deadline; 0 = same as T (none if aper.) */
    int      O;          /* offset / arrival time                            */
    int      P;          /* fixed priority for policy FP: 1 = highest        */
    sim_cs_t cs[SIM_MAX_CS];
    int      ncs;
} sim_task_t;

typedef struct {
    sim_task_t   tasks[SIM_MAX_TASKS];
    int          ntasks;
    char         res_names[SIM_MAX_RES][16];
    int          nres;
    sim_policy_t policy;
    int          quantum;               /* RR only                           */
    sim_proto_t  proto;
    sim_server_t server;                /* aperiodic tasks go to the server  */
    int          srv_T, srv_C, srv_P;   /* server period, capacity, priority */
    int          horizon;               /* 0 = hyperperiod                   */
} sim_cfg_t;

typedef struct {
    int  horizon;
    signed char run[SIM_MAX_TIME];               /* task running at t, -1 idle */
    char state[SIM_MAX_TASKS][SIM_MAX_TIME];     /* see legend in sim_print_gantt */
    int  srv_cap[SIM_MAX_TIME];
    int  released[SIM_MAX_TASKS], done[SIM_MAX_TASKS], misses[SIM_MAX_TASKS];
    int  max_resp[SIM_MAX_TASKS], finish[SIM_MAX_TASKS];
    int  miss_task[SIM_MAX_MISS], miss_time[SIM_MAX_MISS], nmiss_log;
    int  ctx_switches;
    int  deadlock_at;                            /* -1 = no deadlock */
} sim_result_t;

/* Returns 0, or -1 with a message if the configuration is not supported. */
int  sim_run(const sim_cfg_t *cfg, sim_result_t *res);
void sim_print_gantt(const sim_cfg_t *cfg, const sim_result_t *res);
void sim_print_stats(const sim_cfg_t *cfg, const sim_result_t *res);
void sim_analyze(const sim_cfg_t *cfg);           /* theoretical tests */
int  sim_write_csv(const sim_cfg_t *cfg, const sim_result_t *res, const char *path);

const char *sim_policy_name(sim_policy_t p);
const char *sim_proto_name(sim_proto_t p);
const char *sim_server_name(sim_server_t s);
int  sim_hyperperiod(const sim_cfg_t *cfg);

#endif
