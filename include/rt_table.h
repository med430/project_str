/* rt_table.h — shared state: one OWNER per entity, local REPLICAS everywhere else.
 *
 * Rules (they keep the distributed state consistent, milestone 7):
 *   1. Each entity has exactly one owner node (flights -> flight_node, ...).
 *   2. Only the owner changes it: rt_table_update() stores it AND publishes
 *      <ENTITY>_UPDATED with the whole object.
 *   3. Other nodes keep a replica, updated automatically by those events.
 *      A node that starts late asks for a SNAPSHOT_REQUEST and catches up.
 *   4. Real-time tasks read their LOCAL table (rt_table_get): never the network.
 *
 *   rt_table_t *flights = rt_table_create(&rt_ent_flight, 64);
 *   owner  : rt_table_load(flights, "data/flights.csv"); rt_table_own(flights);
 *   replica: rt_table_replicate(flights);
 * Call own/replicate after rt_bus_connect and before rt_bus_start.
 */
#ifndef RT_TABLE_H
#define RT_TABLE_H

#include "rt_entity.h"

typedef struct rt_table rt_table_t;

rt_table_t *rt_table_create(const rt_entity_t *e, int capacity);
int  rt_table_load(rt_table_t *t, const char *path);       /* file -> table, returns count */

int  rt_table_get(rt_table_t *t, const char *key, void *out); /* copy; 0 or -1 if absent */
int  rt_table_at(rt_table_t *t, int index, void *out);        /* for loops: 0..count-1    */
int  rt_table_count(rt_table_t *t);

int  rt_table_put(rt_table_t *t, const void *obj);    /* local insert/replace, no event  */
int  rt_table_update(rt_table_t *t, const void *obj); /* owner: put + publish <E>_UPDATED */

void rt_table_own(rt_table_t *t);        /* this node owns it: answers snapshots      */
void rt_table_replicate(rt_table_t *t);  /* follow the owner's updates + ask snapshot  */
void rt_table_print(rt_table_t *t);

#endif
