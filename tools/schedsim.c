/* schedsim.c — command-line scheduling simulator.
 *
 *   ./build/schedsim FILE [-p POLICY] [-r PROTOCOL] [-s SERVER] [-q QUANTUM]
 *                         [-H HORIZON] [--csv out.csv] [--compare]
 *
 *   POLICY   rm | dm | fp | edf | llf | fifo | sjf | rr      (default rm)
 *   PROTOCOL none | pip | pcp                                (default none)
 *   SERVER   none | background | polling | deferrable | sporadic
 *            (overrides the "server" line of the file)
 *   --compare  runs RM, DM, EDF and LLF on the same task set, side by side
 *
 * Task-set file (one item per line, # = comment):
 *   task      NAME C=6 T=20 [D=20] [O=0] [P=3]
 *   aperiodic NAME C=3 at=7 [D=10] [P=..]
 *   cs        TASK RESOURCE start=1 len=2     (critical section)
 *   server    polling T=8 C=2 [P=1]
 */
#define _GNU_SOURCE
#include "rt_sched.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int find_task(sim_cfg_t *c, const char *name) {
    for (int i = 0; i < c->ntasks; i++) if (strcmp(c->tasks[i].name, name) == 0) return i;
    return -1;
}

static int find_res(sim_cfg_t *c, const char *name) {
    for (int q = 0; q < c->nres; q++) if (strcmp(c->res_names[q], name) == 0) return q;
    if (c->nres >= SIM_MAX_RES) return -1;
    snprintf(c->res_names[c->nres], 16, "%s", name);
    return c->nres++;
}

/* reads "key=value" tokens into the given int pointers */
static void kv(char *rest, const char *key, int *out) {
    char pat[16];
    snprintf(pat, sizeof pat, "%s=", key);
    for (char *tok = strtok(rest, " \t\n"); tok; tok = strtok(NULL, " \t\n"))
        if (strncmp(tok, pat, strlen(pat)) == 0) *out = atoi(tok + strlen(pat));
}

static void get(const char *line, const char *key, int *out) {
    char copy[256];
    snprintf(copy, sizeof copy, "%s", line);
    kv(copy, key, out);
}

static sim_server_t parse_server(const char *s) {
    if (!strcmp(s, "background")) return SIM_SRV_BACKGROUND;
    if (!strcmp(s, "polling"))    return SIM_SRV_POLLING;
    if (!strcmp(s, "deferrable")) return SIM_SRV_DEFERRABLE;
    if (!strcmp(s, "sporadic"))   return SIM_SRV_SPORADIC;
    return SIM_SRV_NONE;
}

static int load(const char *path, sim_cfg_t *c) {
    FILE *f = fopen(path, "r");
    if (!f) { perror(path); return -1; }
    char line[256];
    int lineno = 0;
    while (fgets(line, sizeof line, f)) {
        lineno++;
        char kind[16] = "", a[16] = "", b[16] = "";
        if (sscanf(line, "%15s %15s %15s", kind, a, b) < 1 || kind[0] == '#') continue;
        if (!strcmp(kind, "task") || !strcmp(kind, "aperiodic")) {
            if (c->ntasks >= SIM_MAX_TASKS) { fprintf(stderr, "too many tasks\n"); return -1; }
            sim_task_t *t = &c->tasks[c->ntasks++];
            memset(t, 0, sizeof *t);
            snprintf(t->name, sizeof t->name, "%s", a);
            get(line, "C", &t->C); get(line, "T", &t->T); get(line, "D", &t->D);
            get(line, "O", &t->O); get(line, "P", &t->P); get(line, "at", &t->O);
            if (!strcmp(kind, "aperiodic")) t->T = 0;
            if (t->C <= 0 || (!strcmp(kind, "task") && t->T <= 0)) {
                fprintf(stderr, "%s:%d: task needs C>0 and T>0\n", path, lineno);
                return -1;
            }
        } else if (!strcmp(kind, "cs")) {
            int i = find_task(c, a), q = find_res(c, b);
            if (i < 0 || q < 0 || c->tasks[i].ncs >= SIM_MAX_CS) {
                fprintf(stderr, "%s:%d: bad cs line (declare the task first)\n", path, lineno);
                return -1;
            }
            sim_cs_t *cs = &c->tasks[i].cs[c->tasks[i].ncs++];
            cs->res = q;
            get(line, "start", &cs->start);
            get(line, "len", &cs->len);
        } else if (!strcmp(kind, "server")) {
            c->server = parse_server(a);
            get(line, "T", &c->srv_T); get(line, "C", &c->srv_C); get(line, "P", &c->srv_P);
        } else {
            fprintf(stderr, "%s:%d: unknown line '%s'\n", path, lineno, kind);
            return -1;
        }
    }
    fclose(f);
    return 0;
}

static int parse_policy(const char *s, sim_policy_t *p) {
    static const char *names[] = { "rm", "dm", "fp", "edf", "llf", "fifo", "sjf", "rr" };
    for (int i = 0; i < 8; i++) if (!strcmp(s, names[i])) { *p = (sim_policy_t)i; return 0; }
    return -1;
}

static sim_result_t g_res;   /* large: keep it off the stack */

static void compare(sim_cfg_t *c) {
    sim_policy_t pol[] = { SIM_RM, SIM_DM, SIM_EDF, SIM_LLF };
    printf("\n== Comparison on the same task set (protocol %s) ==\n", sim_proto_name(c->proto));
    printf("%-6s %7s %9s", "policy", "misses", "switches");
    for (int i = 0; i < c->ntasks; i++) printf(" %8s", c->tasks[i].name);
    printf("   <- max response time per task\n");
    for (int k = 0; k < 4; k++) {
        sim_cfg_t cc = *c;
        cc.policy = pol[k];
        if (cc.server != SIM_SRV_NONE && (pol[k] == SIM_EDF || pol[k] == SIM_LLF)) cc.server = SIM_SRV_NONE;
        if (cc.proto == SIM_PROTO_PCP && (pol[k] == SIM_EDF || pol[k] == SIM_LLF)) cc.proto = SIM_PROTO_PIP;
        if (sim_run(&cc, &g_res) < 0) continue;
        int miss = 0;
        for (int i = 0; i < cc.ntasks; i++) miss += g_res.misses[i];
        printf("%-6s %7d %9d", sim_policy_name(pol[k]), miss, g_res.ctx_switches);
        for (int i = 0; i < cc.ntasks; i++) printf(" %8d", g_res.max_resp[i]);
        printf("%s\n", g_res.deadlock_at >= 0 ? "   DEADLOCK" : "");
    }
}

int main(int argc, char **argv) {
    static sim_cfg_t cfg;
    const char *file = NULL, *csv = NULL, *server_override = NULL;
    int do_compare = 0;
    cfg.policy = SIM_RM;
    cfg.quantum = 2;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-p") && i + 1 < argc) {
            if (parse_policy(argv[++i], &cfg.policy) < 0) { fprintf(stderr, "unknown policy\n"); return 1; }
        } else if (!strcmp(argv[i], "-r") && i + 1 < argc) {
            i++;
            cfg.proto = !strcmp(argv[i], "pip") ? SIM_PROTO_PIP : !strcmp(argv[i], "pcp") ? SIM_PROTO_PCP : SIM_PROTO_NONE;
        } else if (!strcmp(argv[i], "-s") && i + 1 < argc) {
            server_override = argv[++i];   /* applied after the file is loaded */
        } else if (!strcmp(argv[i], "-q") && i + 1 < argc) cfg.quantum = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-H") && i + 1 < argc) cfg.horizon = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--csv") && i + 1 < argc) csv = argv[++i];
        else if (!strcmp(argv[i], "--compare")) do_compare = 1;
        else file = argv[i];
    }
    if (!file) {
        fprintf(stderr, "usage: %s FILE [-p rm|dm|fp|edf|llf|fifo|sjf|rr] [-r none|pip|pcp]\n"
                        "       [-s none|background|polling|deferrable|sporadic] [-q quantum]\n"
                        "       [-H horizon] [--csv out.csv] [--compare]\n", argv[0]);
        return 1;
    }
    if (load(file, &cfg) < 0) return 1;
    if (server_override) cfg.server = parse_server(server_override);
    if (cfg.server != SIM_SRV_NONE && cfg.server != SIM_SRV_BACKGROUND && (cfg.srv_T <= 0 || cfg.srv_C <= 0)) {
        fprintf(stderr, "server needs T= and C= in the file\n");
        return 1;
    }

    printf("== %s | policy %s", file, sim_policy_name(cfg.policy));
    if (cfg.policy == SIM_RR) printf(" (quantum %d)", cfg.quantum);
    printf(" | protocol %s | server %s ==\n", sim_proto_name(cfg.proto), sim_server_name(cfg.server));

    if (sim_run(&cfg, &g_res) < 0) return 1;
    sim_print_gantt(&cfg, &g_res);
    sim_print_stats(&cfg, &g_res);
    sim_analyze(&cfg);
    if (csv && sim_write_csv(&cfg, &g_res, csv) == 0) printf("\nschedule written to %s\n", csv);
    if (do_compare) compare(&cfg);
    return 0;
}
