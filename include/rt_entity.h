/* rt_entity.h — entities generated from entities.def + loading from files.
 *
 *   flight_t f;                                   // struct generated from FLIGHT_FIELDS
 *   flight_t all[32];
 *   int n = RT_LOAD("data/flights.csv", flight, all);   // .csv, .json or .jsonl
 *   char json[512];
 *   rt_ent_to_json(&rt_ent_flight, &all[0], json, sizeof json);
 *
 * File formats (same data, pick what is easiest to edit):
 *   .csv   header line = field names, then one row per object (no quoted commas)
 *   .json  one object, or an array of objects
 *   .jsonl one object per line
 * Missing fields stay 0 / "". Unknown columns or keys are ignored (with a warning).
 */
#ifndef RT_ENTITY_H
#define RT_ENTITY_H

#include <stddef.h>

#include "entities.def"

typedef enum { RT_F_STR, RT_F_INT, RT_F_NUM } rt_ftype_t;

typedef struct {
    const char *name;
    rt_ftype_t  type;
    size_t      offset, len;
} rt_field_t;

typedef struct {
    const char       *name;      /* "flight"          */
    size_t            size;      /* sizeof(flight_t)  */
    const rt_field_t *fields;
    int               nfields;
} rt_entity_t;

/* ---- generated: one struct + one descriptor per entity ------------------ */
#define RT_DECL_STR(n, l) char n[l];
#define RT_DECL_INT(n, l) int n;
#define RT_DECL_NUM(n, l) double n;
#define RT_DECL_FIELD(S, T, n, l) RT_DECL_##T(n, l)
#define RT_DECL_ENTITY(e, FIELDS) \
    typedef struct { FIELDS(RT_DECL_FIELD, e##_t) } e##_t; \
    extern const rt_entity_t rt_ent_##e;
RT_ENTITIES(RT_DECL_ENTITY)

/* ---- generic functions (work for every entity) -------------------------- */
const rt_entity_t *rt_entity_find(const char *name);       /* "flight" -> descriptor */
const char *rt_ent_key(const rt_entity_t *e, const void *obj);
/* "FLIGHT_UPDATED" — the event an owner publishes when an object changes */
void rt_ent_event(const rt_entity_t *e, char *out, size_t n);

int  rt_ent_to_json(const rt_entity_t *e, const void *obj, char *buf, size_t n);
/* Fills only the fields present in json (others unchanged): partial updates work. */
int  rt_ent_from_json(const rt_entity_t *e, const char *json, void *obj);
void rt_ent_print(const rt_entity_t *e, const void *obj);

/* Loads up to `max` objects into `array`. Returns the count, or -1. */
int  rt_load(const char *path, const rt_entity_t *e, void *array, int max);
#define RT_LOAD(path, entity, array) \
    rt_load(path, &rt_ent_##entity, array, (int)(sizeof(array) / sizeof((array)[0])))

#endif
