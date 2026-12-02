#define _GNU_SOURCE
#include "rt_entity.h"
#include "rt_log.h"
#include "rt_msg.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* ---- generated descriptors ---------------------------------------------- */
#define RT_DESC_FIELD(S, T, n, l) { #n, RT_F_##T, offsetof(S, n), (l) },
#define RT_DESC_ENTITY(e, FIELDS) \
    static const rt_field_t e##_fields[] = { FIELDS(RT_DESC_FIELD, e##_t) }; \
    const rt_entity_t rt_ent_##e = { #e, sizeof(e##_t), e##_fields, \
                                     (int)(sizeof e##_fields / sizeof e##_fields[0]) };
RT_ENTITIES(RT_DESC_ENTITY)

#define RT_REG(e, FIELDS) &rt_ent_##e,
static const rt_entity_t *const g_all[] = { RT_ENTITIES(RT_REG) };

const rt_entity_t *rt_entity_find(const char *name) {
    for (size_t i = 0; i < sizeof g_all / sizeof g_all[0]; i++)
        if (strcmp(g_all[i]->name, name) == 0) return g_all[i];
    return NULL;
}

const char *rt_ent_key(const rt_entity_t *e, const void *obj) {
    return (const char *)obj + e->fields[0].offset;
}

void rt_ent_event(const rt_entity_t *e, char *out, size_t n) {
    size_t i = 0;
    for (; e->name[i] && i + 1 < n; i++) out[i] = (char)toupper((unsigned char)e->name[i]);
    snprintf(out + i, n - i, "_UPDATED");
}

/* ---- JSON ---------------------------------------------------------------- */
int rt_ent_to_json(const rt_entity_t *e, const void *obj, char *buf, size_t n) {
    size_t used = 0;
    const char *base = obj;
    used += (size_t)snprintf(buf, n, "{");
    for (int i = 0; i < e->nfields && used < n; i++) {
        const rt_field_t *f = &e->fields[i];
        used += (size_t)snprintf(buf + used, n - used, "%s\"%s\":", i ? "," : "", f->name);
        if (used >= n) break;
        if (f->type == RT_F_STR) {
            const char *s = base + f->offset;
            if (used < n) buf[used++] = '"';
            for (; *s && used + 2 < n; s++) {
                if (*s == '"' || *s == '\\') buf[used++] = '\\';
                buf[used++] = *s;
            }
            if (used < n) buf[used++] = '"';
        } else if (f->type == RT_F_INT) {
            used += (size_t)snprintf(buf + used, n - used, "%d", *(const int *)(base + f->offset));
        } else {
            used += (size_t)snprintf(buf + used, n - used, "%g", *(const double *)(base + f->offset));
        }
    }
    if (used + 1 >= n) return -1;
    buf[used++] = '}';
    buf[used] = '\0';
    return (int)used;
}

int rt_ent_from_json(const rt_entity_t *e, const char *json, void *obj) {
    char *base = obj;
    int found = 0;
    for (int i = 0; i < e->nfields; i++) {
        const rt_field_t *f = &e->fields[i];
        double d;
        if (f->type == RT_F_STR) {
            if (json_get_str(json, f->name, base + f->offset, f->len) == 0) found++;
        } else if (json_get_num(json, f->name, &d) == 0) {
            if (f->type == RT_F_INT) *(int *)(base + f->offset) = (int)d;
            else *(double *)(base + f->offset) = d;
            found++;
        }
    }
    return found ? 0 : -1;
}

void rt_ent_print(const rt_entity_t *e, const void *obj) {
    char buf[1024];
    rt_ent_to_json(e, obj, buf, sizeof buf);
    rt_log("%s %s", e->name, buf);
}

/* ---- file loading -------------------------------------------------------- */
static char *read_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) { rt_log("cannot open %s", path); return NULL; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    char *s = malloc((size_t)n + 1);
    if (s && fread(s, 1, (size_t)n, f) != (size_t)n) { free(s); s = NULL; }
    if (s) s[n] = '\0';
    fclose(f);
    return s;
}

static char *trim(char *s) {
    while (isspace((unsigned char)*s)) s++;
    char *end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1])) *--end = '\0';
    return s;
}

static void set_field(const rt_field_t *f, char *base, const char *text) {
    if (f->type == RT_F_STR) snprintf(base + f->offset, f->len, "%s", text);
    else if (f->type == RT_F_INT) *(int *)(base + f->offset) = atoi(text);
    else *(double *)(base + f->offset) = atof(text);
}

static int load_csv(char *text, const char *path, const rt_entity_t *e, char *arr, int max) {
    int map[64], ncols = 0, count = 0, header = 0;
    for (char *line = strtok(text, "\r\n"); line; line = strtok(NULL, "\r\n")) {
        char *l = trim(line);
        if (!*l || *l == '#') continue;
        char *cols[64];
        int nc = 0;
        for (char *p = l; nc < 64;) {           /* split on commas (keeps empty cells) */
            char *comma = strchr(p, ',');
            if (comma) *comma = '\0';
            cols[nc++] = trim(p);
            if (!comma) break;
            p = comma + 1;
        }
        if (!header) {
            header = 1;
            ncols = nc;
            for (int c = 0; c < nc; c++) {
                map[c] = -1;
                for (int k = 0; k < e->nfields; k++)
                    if (strcasecmp(cols[c], e->fields[k].name) == 0) map[c] = k;
                if (map[c] < 0) rt_log("%s: column '%s' is not a field of %s (ignored)", path, cols[c], e->name);
            }
            continue;
        }
        if (count >= max) { rt_log("%s: more than %d rows, rest ignored", path, max); break; }
        char *obj = arr + (size_t)count * e->size;
        memset(obj, 0, e->size);
        for (int c = 0; c < nc && c < ncols; c++)
            if (map[c] >= 0) set_field(&e->fields[map[c]], obj, cols[c]);
        count++;
    }
    return count;
}

/* every top-level object of a JSON array (or a single object) */
static int load_json(char *text, const char *path, const rt_entity_t *e, char *arr, int max) {
    int count = 0, depth = 0, in_str = 0, obj_depth = -1;
    char *start = NULL;
    for (char *p = text; *p; p++) {
        if (in_str) {
            if (*p == '\\' && p[1]) { p++; continue; }
            if (*p == '"') in_str = 0;
            continue;
        }
        if (*p == '"') { in_str = 1; continue; }
        if (*p == '{' || *p == '[') {
            if (*p == '{' && (obj_depth < 0 || depth == obj_depth)) { obj_depth = depth; start = p; }
            depth++;
        } else if (*p == '}' || *p == ']') {
            depth--;
            if (*p == '}' && depth == obj_depth && start) {
                char saved = p[1];
                p[1] = '\0';
                if (count < max) {
                    char *obj = arr + (size_t)count * e->size;
                    memset(obj, 0, e->size);
                    if (rt_ent_from_json(e, start, obj) == 0) count++;
                } else {
                    rt_log("%s: more than %d objects, rest ignored", path, max);
                }
                p[1] = saved;
                start = NULL;
            }
        }
    }
    return count;
}

int rt_load(const char *path, const rt_entity_t *e, void *array, int max) {
    const char *ext = strrchr(path, '.');
    char *text = read_file(path);
    if (!text) return -1;
    int n;
    if (ext && strcasecmp(ext, ".csv") == 0) n = load_csv(text, path, e, array, max);
    else if (ext && (strcasecmp(ext, ".json") == 0 || strcasecmp(ext, ".jsonl") == 0))
        n = load_json(text, path, e, array, max);   /* JSONL = objects one per line */
    else { rt_log("%s: unknown extension (use .csv, .json or .jsonl)", path); n = -1; }
    free(text);
    if (n >= 0) rt_log("loaded %d %s from %s", n, e->name, path);
    return n;
}
