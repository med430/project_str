"""Milestone 2 - train, evaluate, time and export the connection-risk model
on REAL connections (data/connections_bts.csv, built by ai/build_dataset.py).

    python3 ai/train.py            (needs numpy, pandas, scikit-learn)

Split BY DATE (no row of a test day is ever seen in training; a random split
would leak, because one flight appears in several connections):
    train      = days 1-16   fit the models
    validation = days 17-23  choose the decision threshold
    test       = days 24-31  report the numbers (touched once)

Compared: 2 simple rules (what the system had before) and 3 ML models.
Exported, with no ML library needed at run time:
    ai/model.json          gradient-boosted trees -> python/risk_model.py (AI node)
    include/risk_model.h   logistic regression in C -> risk_predict(x) (edge, milestone 6)
    tests/ai_sched_data.h  real test-day connections used by build/ai_sched
    ai/results.txt         the tables for the report
"""
import json
import os
import sys
import time

import numpy as np
import pandas as pd
from sklearn.ensemble import HistGradientBoostingClassifier, RandomForestClassifier
from sklearn.linear_model import LogisticRegression
from sklearn.metrics import (average_precision_score, f1_score, precision_score, recall_score,
                             roc_auc_score)
from sklearn.pipeline import make_pipeline
from sklearn.preprocessing import StandardScaler

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, "python"))
from build_dataset import FEATURES, HUBS, TARGET  # noqa: E402

MIN_CONNECT = 45  # must match build_dataset.py --min-connect

df = pd.read_csv(os.path.join(ROOT, "data", "connections_bts.csv"))
tr, va, te = df[df.day <= 16], df[(df.day > 16) & (df.day <= 23)], df[df.day > 23]
fit_all = df[df.day <= 23]                       # final models: train + validation days
y_va, y_te = va[TARGET].values, te[TARGET].values
out = []
P = out.append

P(f"Data: {len(df)} real connections (BTS, July 2025, hubs {', '.join(sorted(df.hub.unique()))}), "
  f"missed = {df[TARGET].mean():.1%}")
P(f"Split by date: train days 1-16 ({len(tr)}), validation 17-23 ({len(va)}), test 24-31 ({len(te)})")
P(f"Label: missed if real gate-to-gate time < {MIN_CONNECT} min, or the arriving flight was diverted")
P("")


def best_threshold(y, p):
    grid = np.round(np.arange(0.05, 0.95, 0.05), 2)
    return float(max(grid, key=lambda t: f1_score(y, p >= t)))


def timing_us(fn, reps=2000):
    fn()
    t = []
    for _ in range(reps):
        t0 = time.perf_counter()
        fn()
        t.append((time.perf_counter() - t0) * 1e6)
    return float(np.mean(t)), float(np.percentile(t, 99))


# ---- candidates: (name, score function on a dataframe, threshold) -----------------
def remaining(x):
    return (x.sched_conn_min - x.delay_min).values


rows = []
# rule 1 = the watchdog fallback logic; rule 2 = the old ai_stub formula (queue 10 min)
rows.append((f"Rule: remaining < {MIN_CONNECT} min", lambda x: (remaining(x) < MIN_CONNECT).astype(float), 0.5, None))
old = lambda x: 1 / (1 + np.exp(-np.clip(35 - remaining(x), -40, 40)))  # noqa: E731
rows.append(("Rule: old ai_stub formula", old, 0.7, None))

models = {
    "Logistic regression": make_pipeline(StandardScaler(), LogisticRegression(max_iter=2000)),
    "Random forest": RandomForestClassifier(n_estimators=200, max_depth=12, n_jobs=-1, random_state=0),
    "Gradient boosting": HistGradientBoostingClassifier(max_depth=6, random_state=0),
}
for name, m in models.items():
    m.fit(tr[FEATURES], tr[TARGET])
    thr = best_threshold(y_va, m.predict_proba(va[FEATURES])[:, 1])
    rows.append((name, (lambda mm: lambda x: mm.predict_proba(x[FEATURES])[:, 1])(m), thr, m))

hdr = f"{'Method':<28}{'ROC-AUC':>8}{'PR-AUC':>8}{'thr':>6}{'Prec':>7}{'Rec':>7}{'F1':>7}{'missed not seen':>17}{'false alarms':>14}"
P("Test days 24-31 (threshold chosen on validation days, never on test):")
P(hdr)
P("-" * len(hdr))
for name, fn, thr, _ in rows:
    p = fn(te)
    yh = p >= thr
    P(f"{name:<28}{roc_auc_score(y_te, p):>8.3f}{average_precision_score(y_te, p):>8.3f}{thr:>6.2f}"
      f"{precision_score(y_te, yh):>7.2f}{recall_score(y_te, yh):>7.2f}{f1_score(y_te, yh):>7.3f}"
      f"{int(((~yh) & (y_te == 1)).sum()):>17}{int((yh & (y_te == 0)).sum()):>14}")
P(f"(test set: {int(y_te.sum())} missed connections out of {len(y_te)})")
P("")

# ---- final models on days 1-23, exported ---------------------------------------------
gb_thr = [r[2] for r in rows if r[0] == "Gradient boosting"][0]
lr_thr = [r[2] for r in rows if r[0] == "Logistic regression"][0]
gb = HistGradientBoostingClassifier(max_depth=6, random_state=0).fit(fit_all[FEATURES], fit_all[TARGET])
lr = make_pipeline(StandardScaler(), LogisticRegression(max_iter=2000)).fit(fit_all[FEATURES], fit_all[TARGET])
defaults = {f: float(fit_all[f].median()) for f in FEATURES}

trees = []
for (pred,) in gb._predictors:
    n = pred.nodes
    trees.append({"f": n["feature_idx"].astype(int).tolist(), "thr": n["num_threshold"].astype(float).tolist(),
                  "left": n["left"].astype(int).tolist(), "right": n["right"].astype(int).tolist(),
                  "leaf": n["is_leaf"].astype(int).tolist(), "value": n["value"].astype(float).tolist()})
max_depth = max(int(p[0].nodes["depth"].max()) for p in gb._predictors)
model = {"kind": "trees", "features": FEATURES, "threshold": gb_thr, "defaults": defaults,
         "base": float(np.ravel(gb._baseline_prediction)[0]), "trees": trees,
         "source": "BTS On-Time Performance July 2025, days 1-23", "min_connect": MIN_CONNECT}
with open(os.path.join(HERE, "model.json"), "w") as f:
    json.dump(model, f, separators=(",", ":"))

from risk_model import RiskModel  # noqa: E402  (exactly the code the AI node runs)
rm = RiskModel(os.path.join(HERE, "model.json"))
sample = te[FEATURES].head(2000).to_dict("records")
diff = max(abs(rm.predict(r) - q) for r, q in zip(sample, gb.predict_proba(te[FEATURES].head(2000))[:, 1]))
assert diff < 1e-6, diff

sc, clf = lr.named_steps["standardscaler"], lr.named_steps["logisticregression"]
x1 = te[FEATURES].iloc[[0]]
P("Inference time for ONE connection (mean / 99th percentile, microseconds):")
for name, fn in [("Gradient boosting, sklearn", lambda: gb.predict_proba(x1)),
                 ("Logistic regression, sklearn", lambda: lr.predict_proba(x1)),
                 ("Gradient boosting, exported (AI node)", lambda: rm.predict(sample[0]))]:
    m_, p99 = timing_us(fn, 300 if "sklearn" in name else 3000)
    P(f"  {name:<40}{m_:>9.1f}{p99:>9.1f}")
P(f"  exported model: {len(trees)} trees, depth <= {max_depth} -> at most {len(trees) * max_depth} comparisons")
P("")
P(f"Kept for the AI node: gradient boosting (ai/model.json), decision threshold {gb_thr:.2f}")
P(f"Kept for C / edge (include/risk_model.h, milestone 6): logistic regression, threshold {lr_thr:.2f}")
P("")


# ---- C export (logistic regression) -----------------------------------------------------
def c_arr(v):
    return ", ".join(f"{x:.10g}" for x in v)


with open(os.path.join(ROOT, "include", "risk_model.h"), "w") as f:
    f.write(f"""/* risk_model.h — GENERATED by ai/train.py, do not edit (milestone 2).
 *
 * Connection-risk model (logistic regression trained on real BTS connections),
 * usable from any C task:
 *     double x[RISK_N_FEATURES] = {{{", ".join(FEATURES)}}};
 *     double risk = risk_predict(x);           // 0..1, "at risk" if >= RISK_THRESHOLD
 * Cost: {len(FEATURES)} multiply-adds + 1 exp, no allocation, no I/O -> bounded WCET.
 */
#ifndef RISK_MODEL_H
#define RISK_MODEL_H
#include <math.h>

#define RISK_N_FEATURES {len(FEATURES)}
#define RISK_THRESHOLD  {lr_thr:.2f}
static const double RISK_MU[RISK_N_FEATURES]    = {{ {c_arr(sc.mean_)} }};
static const double RISK_SIGMA[RISK_N_FEATURES] = {{ {c_arr(sc.scale_)} }};
static const double RISK_W[RISK_N_FEATURES]     = {{ {c_arr(clf.coef_[0])} }};
static const double RISK_B = {clf.intercept_[0]:.10g};

static inline double risk_predict(const double x[RISK_N_FEATURES]) {{
    double z = RISK_B;
    for (int i = 0; i < RISK_N_FEATURES; i++)
        z += RISK_W[i] * (x[i] - RISK_MU[i]) / RISK_SIGMA[i];
    return 1.0 / (1.0 + exp(-z));
}}
#endif
""")

# ---- real test connections for the milestone-6 experiment -------------------------------
# a REAL burst of delay reports (the milestone-6 situation): the test-day
# (hub, day, hour) whose arriving flights report the largest mean delay,
# among windows holding >= 30 connections of distinct arriving flights.
# Chosen on what is KNOWN at decision time, not on the outcome.
w = te.drop_duplicates(["hub", "day", "in_flight"])
g = w.groupby(["hub", "day", "arr_hour"])["delay_min"].agg(["size", "mean"])
hub_, day_, hour_ = g[g["size"] >= 30].sort_values("mean", ascending=False).index[0]
burst = w[(w.hub == hub_) & (w.day == day_) & (w.arr_hour == hour_)].sample(30, random_state=0)
burst = burst.reset_index(drop=True)
P(f"Milestone-6 burst (tests/ai_sched_data.h): {hub_}, July {day_}, {hour_}:00-{hour_}:59, "
  f"30 real connections, {int(burst[TARGET].sum())} really missed")
P("")
with open(os.path.join(ROOT, "tests", "ai_sched_data.h"), "w") as f:
    f.write(f"/* GENERATED by ai/train.py: 30 REAL connections at {hub_}, July {day_}, {hour_}:00-{hour_}:59\n"
            " * (test days: never used in training), for build/ai_sched (milestone 6).\n"
            " * missed = what really happened. */\n")
    f.write("typedef struct { const char *id; double x[%d]; int missed; } real_conn_t;\n" % len(FEATURES))
    f.write("static const real_conn_t REAL_CONN[] = {\n")
    for r in burst.itertuples(index=False):
        vals = ", ".join(str(int(getattr(r, c))) for c in FEATURES)
        f.write(f'    {{"{dict(HUBS)[r.hub]}{int(r.in_flight)}", {{ {vals} }}, {int(r.missed)} }},\n')
    f.write("};\n#define REAL_CONN_N (int)(sizeof REAL_CONN / sizeof REAL_CONN[0])\n")

# ---- what drives the risk ------------------------------------------------------------------
P("Logistic regression weights (standardized features, + = more risk):")
for n, w in zip(FEATURES, clf.coef_[0]):
    P(f"  {n:<16}{w:+.3f}")
P("")
from risk_model import features_from_payload  # noqa: E402  (same mapping as the AI node)
scen = {  # data/flights.csv + data/scenario.jsonl: security queue 120 -> 12 min, G12 DOWN
    "TU701 (+20, 35 min left, G12 down)": (dict(delay_min=20, conn_min=35, queue_min=12), True, 10),
    "TU702 (+15, 75 min left)": (dict(delay_min=15, conn_min=75, queue_min=12), False, 10),
    "TU703 (+40, 25 min left)": (dict(delay_min=40, conn_min=25, queue_min=12), False, 10),
}
scen = {k: {**features_from_payload(p, down), "arr_hour": h} for k, (p, down, h) in scen.items()}
P("Project scenario (data/scenario.jsonl) with the exported model:")
for k, v in scen.items():
    P(f"  {k:<36} risk = {rm.predict(v):.2f}  -> {'HOLD' if rm.predict(v) >= gb_thr else 'NO_HOLD'}")

text = "\n".join(out)
print(text)
with open(os.path.join(HERE, "results.txt"), "w") as f:
    f.write(text + "\n")
