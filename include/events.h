/* events.h — every event type of the system, in ONE place.
 * Always use these constants: a typo in a string ("DECISON") would fail
 * silently (nobody is subscribed to it); a typo in a constant does not compile.
 * Payloads are described in docs/EVENTS.md. Python: python/rtbus.py has the same names.
 */
#ifndef EVENTS_H
#define EVENTS_H

/* inputs from outside (scenario file, inject.py, the professor) */
#define EV_DELAY_REPORTED    "DELAY_REPORTED"    /* a flight announces a delay      */
#define EV_GATE_DOWN         "GATE_DOWN"         /* a gate becomes unavailable      */
#define EV_QUEUE_UPDATE      "QUEUE_UPDATE"      /* people in a queue (security)    */
#define EV_ICING_ALERT       "ICING_ALERT"       /* a flight needs de-icing         */

/* produced by the nodes */
#define EV_FLIGHT_DELAY      "FLIGHT_DELAY"      /* flight_node: delay detected     */
#define EV_AI_REQUEST        "AI_REQUEST"        /* decision -> ai                  */
#define EV_AI_RISK           "AI_RISK"           /* ai -> decision                  */
#define EV_DECISION          "DECISION"          /* decision: final decision        */
#define EV_GATES_STATE       "GATES_STATE"       /* decision: periodic gate summary */
#define EV_DEICE_DECISION    "DEICE_DECISION"    /* deicing (tutorial node)         */

/* shared state (rt_table.h). <ENTITY>_UPDATED names come from entities.def:
 * FLIGHT_UPDATED, GATE_UPDATED, PAX_GROUP_UPDATED, DEICE_PAD_UPDATED */
#define EV_SNAPSHOT_REQUEST  "SNAPSHOT_REQUEST"
#define EV_FLIGHT_UPDATED    "FLIGHT_UPDATED"
#define EV_GATE_UPDATED      "GATE_UPDATED"
#define EV_PAX_GROUP_UPDATED "PAX_GROUP_UPDATED"
#define EV_DEICE_PAD_UPDATED "DEICE_PAD_UPDATED"

#endif
