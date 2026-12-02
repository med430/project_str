"""GENERATED from include/entities.def by tools/gen_entities.py — do not edit."""
import csv
import json
from dataclasses import dataclass, asdict, fields


@dataclass
class Flight:
    id: str = ""
    pax: int = 0
    transfer_pax: int = 0
    sched_min: int = 0
    delay_min: int = 0
    gate: str = ""
    next_flight: str = ""
    next_dep_min: int = 0
    status: str = ""
    ENTITY = "flight"
    EVENT = "FLIGHT_UPDATED"


@dataclass
class Gate:
    id: str = ""
    terminal: str = ""
    walk_min: int = 0
    state: str = ""
    flight: str = ""
    ENTITY = "gate"
    EVENT = "GATE_UPDATED"


@dataclass
class PaxGroup:
    id: str = ""
    flight: str = ""
    next_flight: str = ""
    count: int = 0
    missing: int = 0
    lost_min: int = 0
    ENTITY = "pax_group"
    EVENT = "PAX_GROUP_UPDATED"


@dataclass
class DeicePad:
    id: str = ""
    state: str = ""
    flight: str = ""
    fluid_l: int = 0
    ENTITY = "deice_pad"
    EVENT = "DEICE_PAD_UPDATED"


ENTITIES = {"flight": Flight, "gate": Gate, "pax_group": PaxGroup, "deice_pad": DeicePad}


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

