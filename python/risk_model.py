"""Connection-risk model at run time (milestone 2) — pure Python, no ML library.

Loads ai/model.json (written by ai/train.py). Two model kinds:
  "trees"    gradient-boosted trees: risk = sigmoid(base + sum of tree leaves)
  "logistic" logistic regression:    risk = sigmoid(b + sum w_i (x_i - mu_i) / sigma_i)
Both have a FIXED worst-case cost (number of trees x max depth, or number of
features), so the inference time is bounded.
"""
import json
import math
import os

DEFAULT_PATH = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                            "ai", "model.json")


def _sigmoid(z):
    if z < -40:
        return 0.0
    if z > 40:
        return 1.0
    return 1.0 / (1.0 + math.exp(-z))


class RiskModel:
    def __init__(self, path=DEFAULT_PATH):
        with open(path) as f:
            p = json.load(f)
        self.kind = p["kind"]
        self.features = p["features"]
        self.threshold = p.get("threshold", 0.5)
        self.defaults = p.get("defaults", {})
        if self.kind == "trees":
            self._base = p["base"]
            self._trees = [(t["f"], t["thr"], t["left"], t["right"], t["leaf"], t["value"]) for t in p["trees"]]
        else:
            self._b = p["b"]
            self._terms = [(w / s, m) for w, s, m in zip(p["w"], p["sigma"], p["mu"])]

    def vector(self, x):
        """dict -> list in model order; missing values -> the training median."""
        return [float(x[n]) if x.get(n) is not None else float(self.defaults.get(n, 0)) for n in self.features]

    def predict(self, x):
        """x: dict keyed by feature name. Returns the risk in [0, 1]."""
        v = self.vector(x)
        if self.kind == "trees":
            z = self._base
            for f, thr, left, right, leaf, value in self._trees:
                n = 0
                while not leaf[n]:
                    n = left[n] if v[f[n]] <= thr[n] else right[n]
                z += value[n]
            return _sigmoid(z)
        z = self._b
        for (k, mu), xi in zip(self._terms, v):
            z += k * (xi - mu)
        return _sigmoid(z)


# ---- from the system's data to the model's inputs ------------------------------------------
REROUTE_MIN = 5   # extra minutes when the arrival gate is DOWN (bus / longer walk): assumption


def features_from_payload(p, gate_down=False, flight=None):
    """AI_REQUEST payload (+ local knowledge) -> model inputs.

    The model was trained on real US hub connections, where connecting
    passengers stay airside. Local conditions our airport adds (security
    re-check, gate change) consume connection time exactly like a delay, so
    they are added to the delay ("effective delay"). This is an assumption,
    documented in docs/AI.md.
    """
    delay = p.get("delay_min", 0)
    conn_left = p.get("conn_min", 60)            # next departure - real arrival
    x = {
        "delay_min": delay + p.get("queue_min", 0) + (REROUTE_MIN if gate_down else 0),
        "sched_conn_min": conn_left + delay,     # = next departure - scheduled arrival
    }
    if flight is not None:                       # flight replica: more context if known
        if getattr(flight, "sched_min", 0):
            x["arr_hour"] = flight.sched_min // 60
    return x
