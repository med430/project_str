/* load_test.c — load every data file (CSV, JSON, JSONL) and print it back.
 * Usage: ./build/load_test        (run from the project folder)
 */
#include "rt_entity.h"
#include "rt_log.h"

#include <stdio.h>
#include <string.h>

int main(void) {
    rt_log_init("load");
    flight_t    flights[16];
    gate_t      gates[16];
    pax_group_t groups[16];
    deice_pad_t pads[8];

    int nf = RT_LOAD("data/flights.csv", flight, flights);
    int ng = RT_LOAD("data/gates.json", gate, gates);
    int np = RT_LOAD("data/pax_groups.jsonl", pax_group, groups);
    int nd = RT_LOAD("data/deice_pads.csv", deice_pad, pads);
    if (nf < 0 || ng < 0 || np < 0 || nd < 0) return 1;

    for (int i = 0; i < nf; i++) rt_ent_print(&rt_ent_flight, &flights[i]);
    for (int i = 0; i < ng; i++) rt_ent_print(&rt_ent_gate, &gates[i]);
    for (int i = 0; i < np; i++) rt_ent_print(&rt_ent_pax_group, &groups[i]);
    for (int i = 0; i < nd; i++) rt_ent_print(&rt_ent_deice_pad, &pads[i]);

    /* fields are plain C struct members */
    rt_log("TU701: %d passengers, %d in connection to %s, gate %s",
           flights[0].pax, flights[0].transfer_pax, flights[0].next_flight, flights[0].gate);

    /* partial update from JSON: only delay_min and status change */
    rt_ent_from_json(&rt_ent_flight, "{\"delay_min\":20,\"status\":\"DELAYED\"}", &flights[0]);
    rt_ent_print(&rt_ent_flight, &flights[0]);
    return 0;
}
