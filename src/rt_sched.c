/* rt_sched.c — tick-by-tick scheduling simulator. See rt_sched.h.
 *
 * Each tick t:
 *   1. release new jobs            4. pick the job to run (policy + protocol)
 *   2. refill the server           5. run it for one tick, free finished resources
 *   3. detect deadline misses      6. record states for the Gantt chart
 */
#define _GNU_SOURCE
#include "rt_sched.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define BIG   1000000L
#define MAXJ  4096

typedef struct {
    int      task, release, absD, rem, progress, active, missed;
    unsigned held;        /* bitmask of resources held        */
    int      blocked_by;  /* job id blocking it, -1 = not     */
    long     rr_stamp;    /* RR queue order                   */
} job_t;

static job_t g_j[MAXJ];
static int   g_nj;
static int   g_holder[SIM_MAX_RES];
static long  g_eff[MAXJ];

/* ---------------------------------------------------------------- helpers */
const char *sim_policy_name(sim_policy_t p) {
    static const char *n[] = { "RM", "DM", "FP", "EDF", "LLF", "FIFO", "SJF", "RR" };
    return n[p];
}
const char *sim_proto_name(sim_proto_t p) {
    static const char *n[] = { "none", "PIP", "PCP" };
    return n[p];
}
const char *sim_server_name(sim_server_t s) {
    static const char *n[] = { "none", "background", "polling", "deferrable", "sporadic" };
    return n[s];
}

static int is_fixed(sim_policy_t p) { return p == SIM_RM || p == SIM_DM || p == SIM_FP; }
static int is_aper(const sim_task_t *t) { return t->T == 0; }

static long rel_deadline(const sim_task_t *t) {
    if (t->D > 0) return t->D;
    return t->T > 0 ? t->T : BIG;
}

/* static priority key of a task (smaller = more urgent), fixed policies only */
static long static_key(const sim_cfg_t *c, const sim_task_t *t) {
    switch (c->policy) {
    case SIM_RM: return t->T > 0 ? t->T : BIG;
    case SIM_DM: return rel_deadline(t);
    case SIM_FP: return t->P > 0 ? t->P : BIG;
    default:     return BIG;
    }
}

static long server_key(const sim_cfg_t *c) {
    if (c->server == SIM_SRV_BACKGROUND) return 2 * BIG;   /* below everything */
    switch (c->policy) {
    case SIM_RM: case SIM_DM: return c->srv_T;
    default:                  return c->srv_P > 0 ? c->srv_P : 1;
    }
}

static long job_key(const sim_cfg_t *c, const job_t *j, int t) {
    const sim_task_t *tk = &c->tasks[j->task];
    switch (c->policy) {
    case SIM_RM: case SIM_DM: case SIM_FP: return static_key(c, tk);
    case SIM_EDF:  return j->absD;
    case SIM_LLF:  return (long)j->absD - t - j->rem;
    case SIM_FIFO: return j->release;
    case SIM_SJF:  return tk->C;
    case SIM_RR:   return j->rr_stamp;
    }
    return BIG;
}

static long gcd(long a, long b) { while (b) { long r = a % b; a = b; b = r; } return a; }

/* Default horizon: the hyperperiod, extended so aperiodic jobs have time to finish. */
int sim_hyperperiod(const sim_cfg_t *c) {
    long h = 1, maxo = 0, aper_arrival = 0, aper_c = 0;
    int any = 0, aper = 0;
    for (int i = 0; i < c->ntasks; i++) {
        const sim_task_t *t = &c->tasks[i];
        if (t->T > 0) {
            if (t->O > maxo) maxo = t->O;
            h = h / gcd(h, t->T) * t->T;
            any = 1;
        } else {
            aper = 1;
            aper_c += t->C;
            if (t->O > aper_arrival) aper_arrival = t->O;
        }
        if (h > SIM_MAX_TIME) return SIM_MAX_TIME;
    }
    if (c->server != SIM_SRV_NONE && c->server != SIM_SRV_BACKGROUND && c->srv_T > 0)
        h = h / gcd(h, c->srv_T) * c->srv_T;
    if (!any) h = 50;
    if (aper) {
        long need = 2 * aper_arrival + aper_c, k = (need + h - 1) / h;
        h *= k < 1 ? 1 : k;
    }
    h += maxo;
    return h > SIM_MAX_TIME ? SIM_MAX_TIME : (int)h;
}

/* resource ceiling = most urgent static key among the tasks that use it */
static long ceiling(const sim_cfg_t *c, int r) {
    long best = BIG;
    for (int i = 0; i < c->ntasks; i++)
        for (int k = 0; k < c->tasks[i].ncs; k++)
            if (c->tasks[i].cs[k].res == r) {
                long key = static_key(c, &c->tasks[i]);
                if (key < best) best = key;
            }
    return best;
}

static void compute_eff(const sim_cfg_t *c, int t) {
    for (int k = 0; k < g_nj; k++) if (g_j[k].active) g_eff[k] = job_key(c, &g_j[k], t);
    if (c->proto == SIM_PROTO_NONE) return;
    for (int pass = 0; pass < SIM_MAX_TASKS + 1; pass++)   /* transitive inheritance */
        for (int k = 0; k < g_nj; k++) {
            int h = g_j[k].blocked_by;
            if (g_j[k].active && h >= 0 && g_j[h].active && g_eff[k] < g_eff[h]) g_eff[h] = g_eff[k];
        }
}

static void unblock_all(void) {
    for (int k = 0; k < g_nj; k++) g_j[k].blocked_by = -1;
}

static void release_res(int jid, int r) {
    if (g_holder[r] == jid) g_holder[r] = -1;
    g_j[jid].held &= ~(1u << r);
    unblock_all();     /* waiting jobs try again */
}

/* Can job b lock resource r now? Returns -1 if yes, else the blocking job. */
static int lock_blocker(const sim_cfg_t *c, int b, int r) {
    int h = g_holder[r];
    if (h >= 0 && h != b) return h;
    if (c->proto != SIM_PROTO_PCP) return -1;
    long sysceil = BIG + 1;
    int who = -1;
    for (int q = 0; q < c->nres; q++) {
        int hq = g_holder[q];
        if (hq >= 0 && hq != b && ceiling(c, q) < sysceil) { sysceil = ceiling(c, q); who = hq; }
    }
    return (who < 0 || g_eff[b] < sysceil) ? -1 : who;
}

static int in_cycle(int start) {
    int k = g_j[start].blocked_by;
    for (int steps = 0; k >= 0 && steps < MAXJ; steps++) {
        if (k == start) return 1;
        k = g_j[k].blocked_by;
    }
    return 0;
}

static void log_miss(sim_result_t *r, int task, int t) {
    r->misses[task]++;
    if (r->nmiss_log < SIM_MAX_MISS) {
        r->miss_task[r->nmiss_log] = task;
        r->miss_time[r->nmiss_log++] = t;
    }
}

/* ------------------------------------------------------------- simulation */
int sim_run(const sim_cfg_t *c, sim_result_t *r) {
    if (c->server != SIM_SRV_NONE && !is_fixed(c->policy)) {
        fprintf(stderr, "servers need a fixed-priority policy (RM, DM or FP)\n");
        return -1;
    }
    if (c->proto == SIM_PROTO_PCP && !is_fixed(c->policy)) {
        fprintf(stderr, "PCP needs a fixed-priority policy (RM, DM or FP)\n");
        return -1;
    }

    memset(r, 0, sizeof *r);
    memset(g_j, 0, sizeof g_j);
    g_nj = 0;
    for (int q = 0; q < SIM_MAX_RES; q++) g_holder[q] = -1;
    r->horizon = c->horizon > 0 ? c->horizon : sim_hyperperiod(c);
    if (r->horizon > SIM_MAX_TIME) r->horizon = SIM_MAX_TIME;
    r->deadlock_at = -1;
    for (int i = 0; i < c->ntasks; i++) r->finish[i] = -1;

    int prev = -1, quantum_used = 0;
    int cap = (c->server == SIM_SRV_SPORADIC) ? c->srv_C : 0;
    int ss_active = 0, ss_start = 0, ss_used = 0;            /* sporadic server */
    int repl_t[256], repl_a[256], nrepl = 0;

    for (int t = 0; t < r->horizon; t++) {
        /* 1. releases */
        for (int i = 0; i < c->ntasks; i++) {
            const sim_task_t *tk = &c->tasks[i];
            int rel = is_aper(tk) ? (t == tk->O) : (t >= tk->O && (t - tk->O) % tk->T == 0);
            if (!rel || g_nj >= MAXJ) continue;
            job_t *j = &g_j[g_nj++];
            j->task = i; j->release = t; j->rem = tk->C; j->active = 1;
            j->absD = (int)(rel_deadline(tk) >= BIG ? BIG : t + rel_deadline(tk));
            j->blocked_by = -1;
            j->rr_stamp = 2L * t;
            r->released[i]++;
        }

        /* pending aperiodic job for the server (oldest first) */
        int aper = -1;
        if (c->server != SIM_SRV_NONE)
            for (int k = 0; k < g_nj; k++)
                if (g_j[k].active && is_aper(&c->tasks[g_j[k].task]) &&
                    (aper < 0 || g_j[k].release < g_j[aper].release)) aper = k;

        /* 2. server capacity */
        if (c->server == SIM_SRV_POLLING && t % c->srv_T == 0) cap = aper >= 0 ? c->srv_C : 0;
        if (c->server == SIM_SRV_DEFERRABLE && t % c->srv_T == 0) cap = c->srv_C;
        if (c->server == SIM_SRV_SPORADIC)
            for (int k = 0; k < nrepl; k++)
                if (repl_t[k] == t) { cap += repl_a[k]; if (cap > c->srv_C) cap = c->srv_C; }
        r->srv_cap[t] = cap;

        /* 3. deadline misses */
        for (int k = 0; k < g_nj; k++)
            if (g_j[k].active && !g_j[k].missed && t >= g_j[k].absD) {
                g_j[k].missed = 1;
                log_miss(r, g_j[k].task, g_j[k].absD);
            }

        /* RR: quantum used up -> back of the queue */
        if (c->policy == SIM_RR && prev >= 0 && g_j[prev].active && quantum_used >= c->quantum) {
            g_j[prev].rr_stamp = 2L * t + 1;
            quantum_used = 0;
        }

        /* 4. choose */
        int chosen = -1, via_server = 0;
        for (int iter = 0; iter < 64; iter++) {
            compute_eff(c, t);
            int best = -1;
            long bk = 0;
            via_server = 0;
            int keep = prev >= 0 && g_j[prev].active && g_j[prev].blocked_by < 0 &&
                       !(c->server != SIM_SRV_NONE && is_aper(&c->tasks[g_j[prev].task]));
            if (keep && (c->policy == SIM_FIFO || c->policy == SIM_SJF)) best = prev;       /* non-preemptive */
            else if (keep && c->policy == SIM_RR && quantum_used > 0 && quantum_used < c->quantum) best = prev;
            else {
                for (int k = 0; k < g_nj; k++) {
                    const job_t *j = &g_j[k];
                    if (!j->active || j->blocked_by >= 0) continue;
                    if (c->server != SIM_SRV_NONE && is_aper(&c->tasks[j->task])) continue;
                    long key = g_eff[k];
                    if (best < 0 || key < bk ||
                        (key == bk && (k == prev ||
                         (best != prev && (j->release < g_j[best].release ||
                          (j->release == g_j[best].release && j->task < g_j[best].task)))))) {
                        best = k; bk = key;
                    }
                }
                if (aper >= 0 && (c->server == SIM_SRV_BACKGROUND || cap > 0)) {
                    long sk = server_key(c);
                    if (best < 0 || sk < bk) { best = aper; via_server = 1; }
                }
            }
            if (best < 0) break;

            /* resource locking (critical sections starting now) */
            int blocker = -1;
            if (!via_server) {
                const sim_task_t *tk = &c->tasks[g_j[best].task];
                for (int s = 0; s < tk->ncs && blocker < 0; s++)
                    if (tk->cs[s].start == g_j[best].progress)
                        blocker = lock_blocker(c, best, tk->cs[s].res);
                if (blocker >= 0) { g_j[best].blocked_by = blocker; continue; }
                for (int s = 0; s < tk->ncs; s++)
                    if (tk->cs[s].start == g_j[best].progress) {
                        g_holder[tk->cs[s].res] = best;
                        g_j[best].held |= 1u << tk->cs[s].res;
                    }
            }
            chosen = best;
            break;
        }

        /* deadlock: a cycle of blocked jobs */
        for (int k = 0; k < g_nj; k++)
                if (g_j[k].active && g_j[k].blocked_by >= 0 && in_cycle(k)) { r->deadlock_at = t; break; }

        /* 6a. states before running */
        for (int i = 0; i < c->ntasks; i++) r->state[i][t] = '.';
        for (int k = 0; k < g_nj; k++)
            if (g_j[k].active)
                r->state[g_j[k].task][t] = g_j[k].blocked_by >= 0 ? 'b' : '-';
        if (r->deadlock_at >= 0) { r->run[t] = -1; r->horizon = t + 1; break; }

        /* 5. run one tick */
        r->run[t] = -1;
        if (chosen >= 0) {
            job_t *j = &g_j[chosen];
            const sim_task_t *tk = &c->tasks[j->task];
            r->run[t] = (signed char)j->task;
            r->state[j->task][t] = j->held ? '*' : '#';
            j->rem--;
            j->progress++;
            if (via_server && c->server != SIM_SRV_BACKGROUND) cap--;
            if (via_server && c->server == SIM_SRV_SPORADIC) {
                if (!ss_active) { ss_active = 1; ss_start = t; ss_used = 0; }
                ss_used++;
            }
            for (int s = 0; s < tk->ncs; s++)
                if (tk->cs[s].start + tk->cs[s].len == j->progress) release_res(chosen, tk->cs[s].res);
            if (chosen != prev) { r->ctx_switches++; quantum_used = 0; }
            quantum_used++;
            if (j->rem == 0) {
                j->active = 0;
                for (int q = 0; q < c->nres; q++) if (j->held & (1u << q)) release_res(chosen, q);
                int resp = t + 1 - j->release;
                if (resp > r->max_resp[j->task]) r->max_resp[j->task] = resp;
                r->done[j->task]++;
                r->finish[j->task] = t + 1;
                if (!j->missed && t + 1 > j->absD) { j->missed = 1; log_miss(r, j->task, j->absD); }
            }
        }
        prev = chosen;

        /* server bookkeeping after the tick */
        int still = 0;
        for (int k = 0; k < g_nj; k++)
            if (g_j[k].active && is_aper(&c->tasks[g_j[k].task]) && g_j[k].release <= t) still = 1;
        if (c->server == SIM_SRV_POLLING && via_server && !still) cap = 0;   /* idle: loses it */
        if (c->server == SIM_SRV_SPORADIC && ss_active && (cap == 0 || !still)) {
            if (nrepl < 256) { repl_t[nrepl] = ss_start + c->srv_T; repl_a[nrepl++] = ss_used; }
            ss_active = 0;
        }
    }
    return 0;
}

/* ----------------------------------------------------------------- output */
void sim_print_gantt(const sim_cfg_t *c, const sim_result_t *r) {
    const int W = 100;
    int show_srv = c->server != SIM_SRV_NONE && c->server != SIM_SRV_BACKGROUND;
    for (int from = 0; from < r->horizon; from += W) {
        int to = from + W < r->horizon ? from + W : r->horizon;
        char ruler[W + 16];
        memset(ruler, ' ', sizeof ruler);
        for (int t = from; t < to; t++)
            if (t % 10 == 0) {
                char num[8];
                int n = snprintf(num, sizeof num, "%d", t);
                if (t - from + n <= W) memcpy(ruler + (t - from), num, (size_t)n);
            }
        ruler[to - from] = '\0';
        printf("\n%-8s %s\n", "t", ruler);
        printf("%-8s ", "");
        for (int t = from; t < to; t++) putchar(t % 5 == 0 ? '|' : ' ');
        putchar('\n');
        for (int i = 0; i < c->ntasks; i++) {
            printf("%-8s ", c->tasks[i].name);
            for (int t = from; t < to; t++) putchar(r->state[i][t]);
            putchar('\n');
        }
        if (show_srv) {
            printf("%-8s ", "srv cap");
            for (int t = from; t < to; t++) putchar(r->srv_cap[t] > 9 ? '+' : '0' + r->srv_cap[t]);
            putchar('\n');
        }
    }
    printf("\nlegend: # running   * running inside a critical section   - ready, waiting\n"
           "        b blocked on a resource   . nothing to do\n");
}

void sim_print_stats(const sim_cfg_t *c, const sim_result_t *r) {
    printf("\n%-8s %4s %4s %4s %4s %6s %5s %6s %6s\n",
           "task", "C", "T", "D", "O", "jobs", "done", "maxR", "misses");
    for (int i = 0; i < c->ntasks; i++) {
        const sim_task_t *t = &c->tasks[i];
        if (is_aper(t)) {
            printf("%-8s %4d %4s %4s %4d %6d %5d %6d %6d   aperiodic: arrives %d, ",
                   t->name, t->C, "-", "-", t->O, r->released[i], r->done[i],
                   r->max_resp[i], r->misses[i], t->O);
            if (r->finish[i] >= 0) printf("finishes %d\n", r->finish[i]);
            else printf("never finishes\n");
        } else {
            printf("%-8s %4d %4d %4ld %4d %6d %5d %6d %6d\n", t->name, t->C, t->T,
                   rel_deadline(t), t->O, r->released[i], r->done[i], r->max_resp[i], r->misses[i]);
        }
    }
    int busy = 0;
    for (int t = 0; t < r->horizon; t++) if (r->run[t] >= 0) busy++;
    printf("\nCPU busy %d/%d ticks, %d context switches\n", busy, r->horizon, r->ctx_switches);
    for (int k = 0; k < r->nmiss_log; k++)
        printf("DEADLINE MISS: %s, deadline t=%d\n", c->tasks[r->miss_task[k]].name, r->miss_time[k]);
    if (r->deadlock_at >= 0) printf("DEADLOCK at t=%d: jobs wait for each other forever\n", r->deadlock_at);
}

int sim_write_csv(const sim_cfg_t *c, const sim_result_t *r, const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "t,running");
    for (int i = 0; i < c->ntasks; i++) fprintf(f, ",%s", c->tasks[i].name);
    fprintf(f, ",server_cap\n");
    for (int t = 0; t < r->horizon; t++) {
        fprintf(f, "%d,%s", t, r->run[t] >= 0 ? c->tasks[(int)r->run[t]].name : "idle");
        for (int i = 0; i < c->ntasks; i++) fprintf(f, ",%c", r->state[i][t]);
        fprintf(f, ",%d\n", r->srv_cap[t]);
    }
    fclose(f);
    return 0;
}

/* --------------------------------------------------------------- analysis */
void sim_analyze(const sim_cfg_t *c) {
    double U = 0, dens = 0;
    int n = 0, implicit = 1;
    for (int i = 0; i < c->ntasks; i++) {
        const sim_task_t *t = &c->tasks[i];
        if (is_aper(t)) continue;
        U += (double)t->C / t->T;
        dens += (double)t->C / (rel_deadline(t) < t->T ? rel_deadline(t) : t->T);
        if (rel_deadline(t) != t->T) implicit = 0;
        n++;
    }
    int srv = c->server != SIM_SRV_NONE && c->server != SIM_SRV_BACKGROUND;
    if (srv) { U += (double)c->srv_C / c->srv_T; dens += (double)c->srv_C / c->srv_T; n++; }
    printf("\n== Schedulability tests ==\n");
    printf("U = sum(C/T) = %.3f%s\n", U, srv ? " (server included)" : "");

    if (is_fixed(c->policy)) {
        double bound = n * (pow(2.0, 1.0 / n) - 1);
        printf("Liu & Layland bound n(2^(1/n)-1) = %.3f for n=%d -> %s\n", bound, n,
               U <= bound ? "U <= bound: schedulable under RM (sufficient test)"
                          : "U > bound: inconclusive, see response times below");
        printf("Response-time analysis (%s, protocol %s):  R = C + B + sum(ceil(R/Tj)*Cj)\n",
               sim_policy_name(c->policy), sim_proto_name(c->proto));
        for (int i = 0; i < c->ntasks; i++) {
            const sim_task_t *ti = &c->tasks[i];
            if (is_aper(ti)) continue;
            long ki = static_key(c, ti);
            /* blocking from lower-priority critical sections */
            long B = 0;
            int unbounded = 0;
            for (int q = 0; q < c->nres; q++) {
                if (ceiling(c, q) > ki) continue;
                long worst = 0;
                for (int j = 0; j < c->ntasks; j++) {
                    if (j == i || static_key(c, &c->tasks[j]) <= ki) continue;
                    for (int s = 0; s < c->tasks[j].ncs; s++)
                        if (c->tasks[j].cs[s].res == q && c->tasks[j].cs[s].len > worst)
                            worst = c->tasks[j].cs[s].len;
                }
                if (!worst) continue;
                int uses = 0;
                for (int s = 0; s < ti->ncs; s++) if (ti->cs[s].res == q) uses = 1;
                if (c->proto == SIM_PROTO_NONE) { if (uses) unbounded = 1; }
                else if (c->proto == SIM_PROTO_PCP) { if (worst > B) B = worst; }
                else B += worst;
            }
            long R = ti->C + B, prevR = -1, D = rel_deadline(ti);
            while (R != prevR && R <= D) {
                prevR = R;
                R = ti->C + B;
                for (int j = 0; j < c->ntasks; j++) {
                    const sim_task_t *tj = &c->tasks[j];
                    if (j == i || is_aper(tj) || static_key(c, tj) > ki) continue;
                    R += (long)ceil((double)prevR / tj->T) * tj->C;
                }
                if (srv && server_key(c) < ki) R += (long)ceil((double)prevR / c->srv_T) * c->srv_C;
            }
            if (unbounded)
                printf("  %-8s B=?   R=?    D=%-4ld unknown: no protocol, blocking is unbounded "
                       "(priority inversion) -> use PIP or PCP\n", ti->name, D);
            else
                printf("  %-8s B=%-3ld R=%-4ld D=%-4ld %s\n", ti->name, B, R, D, R <= D ? "ok" : "MISS");
        }
    }
    if (implicit)
        printf("EDF / LLF (D = T): schedulable  <=>  U <= 1  ->  %s\n", U <= 1.0 ? "yes" : "no");
    else
        printf("EDF / LLF (D < T): sum(C/min(D,T)) = %.3f <= 1 is sufficient -> %s\n",
               dens, dens <= 1.0 ? "schedulable" : "inconclusive");
}
