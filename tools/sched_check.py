import math
import sys
from functools import reduce

AIRPORT = [("events", 5, 20, 20), ("queues", 10, 50, 50), ("ai", 20, 100, 100)]
WITH_ALERT = AIRPORT + [("alert", 2, 100, 5)]
OVERLOAD = AIRPORT + [("gates", 12, 40, 40)]


def lcm(a, b):
    return a * b // math.gcd(a, b)


def utilization(tasks):
    return sum(c / t for _, c, t, _ in tasks)


def ll_bound(n):
    return n * (2 ** (1.0 / n) - 1)


def priority_order(tasks, policy):
    key = (lambda t: t[2]) if policy == "RM" else (lambda t: t[3])
    return sorted(tasks, key=key)


def response_times(tasks, policy):
    ordered = priority_order(tasks, policy)
    out = {}
    for i, (name, c, t, d) in enumerate(ordered):
        r = c
        for _ in range(1000):
            nxt = c + sum(math.ceil(r / tj) * cj for _, cj, tj, _ in ordered[:i])
            if nxt == r or nxt > 10 * t:
                r = nxt
                break
            r = nxt
        out[name] = (r, d, r <= d)
    return out


def simulate(tasks, policy, horizon=None):
    if horizon is None:
        horizon = reduce(lcm, [t for _, _, t, _ in tasks])
    rank = {n: i for i, (n, *_ ) in enumerate(priority_order(tasks, "RM" if policy == "RM" else "DM"))}
    jobs = []
    for name, c, t, d in tasks:
        for k in range(horizon // t):
            jobs.append({"name": name, "rel": k * t, "dl": k * t + d, "rem": c, "end": None})
    timeline = []
    for now in range(horizon):
        ready = [j for j in jobs if j["rel"] <= now and j["rem"] > 0]
        if not ready:
            timeline.append(".")
            continue
        if policy == "EDF":
            j = min(ready, key=lambda x: (x["dl"], x["rel"], rank[x["name"]]))
        else:
            j = min(ready, key=lambda x: (rank[x["name"]], x["rel"]))
        j["rem"] -= 1
        timeline.append(j["name"])
        if j["rem"] == 0:
            j["end"] = now + 1
    misses = []
    worst = {}
    for j in jobs:
        end = j["end"] if j["end"] is not None else horizon
        resp = end - j["rel"]
        worst[j["name"]] = max(worst.get(j["name"], 0), resp)
        if j["end"] is None or j["end"] > j["dl"]:
            misses.append((j["name"], j["rel"], j["dl"], j["end"]))
    return timeline, worst, misses


def gantt(timeline, tasks, upto=100):
    names = [n for n, *_ in tasks]
    for n in names:
        row = "".join("#" if timeline[i] == n else "-" for i in range(min(upto, len(timeline))))
        print(f"{n:>10} |" + row)
    ruler = "".join(str((i // 10) % 10) if i % 10 == 0 else " " for i in range(min(upto, len(timeline))))
    print(f"{'ms':>10} |" + ruler)


def report(title, tasks, horizon_show=100):
    n = len(tasks)
    u = utilization(tasks)
    print("=" * 70)
    print(title)
    print("=" * 70)
    for name, c, t, d in tasks:
        print(f"{name:>10}  C={c:<3} T={t:<4} D={d:<4} C/T={c / t:.3f}")
    print(f"U = {u:.4f}   LL bound(n={n}) = {ll_bound(n):.4f}   U<=1: {u <= 1} (EDF exact test only when D=T)")
    if u <= ll_bound(n):
        print("Liu & Layland: U <= bound -> RM schedulable (sufficient test passes)")
    else:
        print("Liu & Layland: U > bound -> test INCONCLUSIVE (not a proof of failure)")
    for policy in ("RM", "DM"):
        print(f"\nResponse-time analysis {policy} (priority order: "
              + " > ".join(x[0] for x in priority_order(tasks, policy)) + ")")
        for name, (r, d, ok) in response_times(tasks, policy).items():
            print(f"  {name:>10}: R={r:<5} D={d:<4} {'OK' if ok else 'MISS'}")
    for policy in ("RM", "DM", "EDF"):
        tl, worst, misses = simulate(tasks, policy)
        print(f"\n--- {policy} simulation, first {horizon_show} ms (# = running, - = not running) ---")
        gantt(tl, tasks, horizon_show)
        print("worst observed response:", worst)
        print("deadline misses:", len(misses), misses[:6])


if __name__ == "__main__":
    which = sys.argv[1] if len(sys.argv) > 1 else "all"
    if which in ("airport", "all"):
        report("airport.txt (PDF example)", AIRPORT)
    if which in ("dm", "all"):
        report("airport_dm.txt (airport + alert C=2 T=100 D=5)", WITH_ALERT)
    if which in ("overload", "all"):
        report("airport_overload.txt (airport + gates C=12 T=40)", OVERLOAD)
