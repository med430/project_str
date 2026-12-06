"""Milestone 2 - REAL training data: connections rebuilt from US flight records.

Source: BTS "Reporting Carrier On-Time Performance" (US DOT, public domain),
one row per real flight with scheduled and actual times.
https://transtats.bts.gov/DatabaseInfo.asp?QO_VQ=EFD

No public dataset tells which passenger missed which connection (airline data).
So we REBUILD connections at 5 big hubs, from real times:
  - a connection = a flight arriving at the hub + a flight of the same airline
    leaving the hub MIN_CONNECT..180 min later (scheduled), different aircraft;
  - label "missed" = the REAL gate-to-gate time (actual departure of the 2nd
    flight - actual arrival of the 1st) is shorter than MIN_CONNECT minutes,
    or the 1st flight was diverted.
Every time is real; the only assumption is MIN_CONNECT (minimum time a
passenger needs at the hub), see --min-connect (default 45 min:
an international hub; real international MCTs are 60-85 min, US domestic ~30-45).

Features = what the system KNOWS when the arriving flight takes off from its
origin (the moment the AI is asked). Its arrival delay is NOT used (unknown
then: it would be cheating / data leakage):
    delay_min       departure delay of the arriving flight (min)
    taxi_out_min    its taxi-out at the origin (min)
    block_min       its scheduled gate-to-gate duration (min)
    sched_conn_min  scheduled connection time at the hub (min)
    arr_hour        scheduled arrival hour at the hub (congestion)
    next_ac_delay   departure delay of the aircraft that will fly the next
                    flight, if it has already left (0 otherwise) — a late
                    aircraft makes the next flight late, which SAVES connections

Usage: python3 ai/build_dataset.py BTS.zip|BTS.csv [--min-connect 30] [--per-arrival 4]
Output: data/connections_bts.csv
"""
import argparse
import os
import zipfile

import numpy as np
import pandas as pd

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HUBS = [("ATL", "DL"), ("DFW", "AA"), ("CLT", "AA"), ("DEN", "UA"), ("ORD", "UA")]
FEATURES = ["delay_min", "taxi_out_min", "block_min", "sched_conn_min", "arr_hour", "next_ac_delay"]
TARGET = "missed"
COLS = ["FlightDate", "Reporting_Airline", "Tail_Number", "Flight_Number_Reporting_Airline", "Origin", "Dest",
        "CRSDepTime", "DepDelay", "TaxiOut", "CRSArrTime", "ArrDelay", "Cancelled", "Diverted", "CRSElapsedTime"]


def hhmm_to_min(x):
    x = x.astype(int)
    return (x // 100) * 60 + x % 100


def read_bts(path):
    if path.endswith(".zip"):
        with zipfile.ZipFile(path) as z:
            name = next(n for n in z.namelist() if n.endswith(".csv"))
            with z.open(name) as f:
                return pd.read_csv(f, usecols=COLS, low_memory=False)
    return pd.read_csv(path, usecols=COLS, low_memory=False)


def build(df, min_connect=45, per_arrival=4, seed=0):
    rng = np.random.default_rng(seed)
    day0 = pd.to_datetime(df.FlightDate).min()
    df = df.assign(day=(pd.to_datetime(df.FlightDate) - day0).dt.days)
    rows = []
    for hub, al in HUBS:
        # ---- arriving flights (times in HUB local minutes since the month start)
        a = df[(df.Dest == hub) & (df.Reporting_Airline == al) & (df.Cancelled == 0)].copy()
        crs_dep = hhmm_to_min(a.CRSDepTime)
        crs_arr = hhmm_to_min(a.CRSArrTime % 2400)
        a["arr_s"] = a.day * 1440 + crs_arr + np.where(crs_arr < crs_dep - 120, 1440, 0)  # overnight
        a["dep_hub"] = a.arr_s - a.CRSElapsedTime                    # its departure, in hub time
        a["takeoff"] = a.dep_hub + a.DepDelay.fillna(0) + a.TaxiOut.fillna(0)  # decision instant
        a["arr_a"] = a.arr_s + a.ArrDelay                            # real arrival (label only)
        a = a.dropna(subset=["DepDelay", "TaxiOut", "CRSElapsedTime"])
        a = a[(a.Diverted == 1) | a.ArrDelay.notna()]

        # ---- departing flights
        d = df[(df.Origin == hub) & (df.Reporting_Airline == al) & (df.Cancelled == 0)
               & df.DepDelay.notna()].copy()
        d["dep_s"] = d.day * 1440 + hhmm_to_min(d.CRSDepTime)
        d["dep_a"] = d.dep_s + d.DepDelay
        # aircraft of each departing flight: its previous leg into the hub (same tail)
        prev = a[["Tail_Number", "arr_s", "dep_hub", "DepDelay"]].dropna(subset=["Tail_Number"])
        prev = prev.sort_values("arr_s")
        d = d.sort_values("dep_s")
        d = pd.merge_asof(d, prev.rename(columns={"arr_s": "p_arr", "dep_hub": "p_dep_hub", "DepDelay": "p_delay"}),
                          left_on="dep_s", right_on="p_arr", by="Tail_Number", direction="backward",
                          tolerance=600)
        d = d.sort_values("dep_s").reset_index(drop=True)
        dep_s = d.dep_s.values

        for r in a.itertuples(index=False):
            lo, hi = np.searchsorted(dep_s, [r.arr_s + max(35, min_connect), r.arr_s + 180])
            if hi <= lo:
                continue
            cand = rng.choice(np.arange(lo, hi), size=min(per_arrival, hi - lo), replace=False)
            for j in cand:
                o = d.iloc[j]
                if isinstance(r.Tail_Number, str) and o.Tail_Number == r.Tail_Number:
                    continue                                        # same aircraft: not a connection
                # next aircraft's delay is known only if it has left before our decision instant
                known = pd.notna(o.p_delay) and (o.p_dep_hub + o.p_delay) <= r.takeoff
                missed = 1 if r.Diverted == 1 else int((o.dep_a - r.arr_a) < min_connect)
                rows.append((hub, int(r.day) + 1, r.Flight_Number_Reporting_Airline,
                             int(o.Flight_Number_Reporting_Airline),
                             r.DepDelay, r.TaxiOut, r.CRSElapsedTime, o.dep_s - r.arr_s,
                             int((r.arr_s % 1440) // 60), o.p_delay if known else 0.0, missed))
    out = pd.DataFrame(rows, columns=["hub", "day", "in_flight", "out_flight"] + FEATURES + [TARGET])
    for c in FEATURES:
        out[c] = out[c].round().astype(int)
    return out


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("bts")
    ap.add_argument("--min-connect", type=int, default=45)
    ap.add_argument("--per-arrival", type=int, default=4)
    ap.add_argument("--out", default=os.path.join(ROOT, "data", "connections_bts.csv"))
    args = ap.parse_args()
    df = read_bts(args.bts)
    print(f"{len(df)} flights read")
    out = build(df, args.min_connect, args.per_arrival)
    out.to_csv(args.out, index=False)
    print(f"{len(out)} connections -> {args.out} | missed: {out[TARGET].mean():.1%}")
    print(out.groupby("hub")[TARGET].agg(["size", "mean"]).round(3).to_string())
