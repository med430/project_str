"""Generates python/entities.py from include/entities.def (run: make entities).

entities.def stays the single source of truth: C and Python always agree.
"""
import re
import sys

src = open(sys.argv[1] if len(sys.argv) > 1 else "include/entities.def").read()

# FIELDS lists:  #define FLIGHT_FIELDS(X, S) \  X(S, STR, id, 8) ...
lists = {}
for m in re.finditer(r"#define\s+(\w+_FIELDS)\(X,\s*S\)((?:.*\\\n)*.*)", src):
    lists[m.group(1)] = re.findall(r"X\(S,\s*(STR|INT|NUM),\s*(\w+),\s*(\d+)\)", m.group(2))

# RT_ENTITIES:  E(flight, FLIGHT_FIELDS)
reg = re.search(r"#define\s+RT_ENTITIES\(E\)((?:.*\\\n)*.*)", src).group(1)
entities = re.findall(r"E\((\w+),\s*(\w+)\)", reg)

PY = {"STR": ("str", '""'), "INT": ("int", "0"), "NUM": ("float", "0.0")}
out = ['"""GENERATED from include/entities.def by tools/gen_entities.py — do not edit."""',
       "import csv", "import json", "from dataclasses import dataclass, asdict, fields", ""]

for name, fields_macro in entities:
    cls = "".join(p.capitalize() for p in name.split("_"))
    out += ["", "@dataclass", f"class {cls}:"]
    for ftype, fname, _ in lists[fields_macro]:
        out.append(f"    {fname}: {PY[ftype][0]} = {PY[ftype][1]}")
    out += [f'    ENTITY = "{name}"', f'    EVENT = "{name.upper()}_UPDATED"', ""]

out += ["", "ENTITIES = {" + ", ".join(f'"{n}": ' + "".join(p.capitalize() for p in n.split("_"))
                                     for n, _ in entities) + "}", "", '''
def key(obj):
    """The key is the first field."""
    return getattr(obj, fields(obj)[0].name)


def from_dict(cls, d, base=None):
    """Builds (or updates `base`) from a dict; missing fields keep their value."""
    obj = base if base is not None else cls()
    for f in fields(cls):
        if f.name in d and d[f.name] is not None and d[f.name] != "":
            setattr(obj, f.name, f.type(d[f.name]) if f.type is not str else str(d[f.name]))
        elif f.name in d and f.type is str:
            setattr(obj, f.name, "")
    return obj


def to_dict(obj):
    return asdict(obj)


def load(path, cls):
    """Loads a list of objects from .csv, .json (object or array) or .jsonl."""
    if path.endswith(".csv"):
        with open(path, newline="") as f:
            rows = [l for l in f if l.strip() and not l.lstrip().startswith("#")]
        return [from_dict(cls, r) for r in csv.DictReader(rows)]
    if path.endswith(".jsonl"):
        with open(path) as f:
            return [from_dict(cls, json.loads(l)) for l in f if l.strip() and not l.startswith("#")]
    if path.endswith(".json"):
        with open(path) as f:
            data = json.load(f)
        return [from_dict(cls, d) for d in (data if isinstance(data, list) else [data])]
    raise ValueError(f"{path}: use .csv, .json or .jsonl")


class Replica:
    """Local copy of one entity, kept up to date from <ENTITY>_UPDATED events."""
    def __init__(self, node, cls):
        self.cls, self.rows = cls, {}
        node.subscribe(cls.EVENT, self._on_update)
        node.publish("SNAPSHOT_REQUEST", {"entity": cls.ENTITY})

    def _on_update(self, msg):
        k = msg["payload"].get(fields(self.cls)[0].name)
        if k:
            self.rows[k] = from_dict(self.cls, msg["payload"], self.rows.get(k))

    def get(self, k):
        return self.rows.get(k)
''']
print("\n".join(out))
