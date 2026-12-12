#!/usr/bin/env python3
# Copyright (C) 2026 GrizzlyOne95; LGPL-3.0-or-later
"""Turn exu_mocap recordings into a behaviour profile for exu_habit.

    python tools/mocap_profile.py BZLogger.txt [more logs...] -o profile.lua
    python tools/mocap_profile.py BZLogger.txt --json

Reads every "[MOCAP] kind k=v ...;" record (BZLogger.txt glues the next
timestamp onto a mission print, so records are cut at their ";"). Several logs
or sessions are pooled. The output is a Lua file that returns one table; a
mission loads it and passes it to exu_habit (see Docs/AI_AIM.md).

Only combat time counts toward movement figures: samples with a target within
--combat-range metres (default 400).
"""

from __future__ import annotations

import argparse
import json
import math
import re
import sys
from collections import Counter
from typing import Iterable

RECORD = re.compile(r"\[MOCAP\] (\w+)((?: [^\s;=]+=[^\s;]*)*);")
RANGE_BANDS = (75.0, 150.0, 250.0)


def parse(text: str) -> list[tuple[str, dict[str, str]]]:
    records = []
    for match in RECORD.finditer(text):
        fields = {}
        for pair in match.group(2).split():
            key, _, value = pair.partition("=")
            fields[key] = value
        records.append((match.group(1), fields))
    return records


def num(fields: dict[str, str], key: str) -> float | None:
    value = fields.get(key)
    if value in (None, "", "-"):
        return None
    try:
        result = float(value)
    except ValueError:
        return None
    return result if math.isfinite(result) else None


def quantile(values: list[float], q: float) -> float | None:
    if not values:
        return None
    ordered = sorted(values)
    pos = (len(ordered) - 1) * q
    lo, hi = math.floor(pos), math.ceil(pos)
    return ordered[lo] + (ordered[hi] - ordered[lo]) * (pos - lo)


def band(distance: float | None) -> int:
    if distance is None:
        return len(RANGE_BANDS)
    for i, edge in enumerate(RANGE_BANDS):
        if distance < edge:
            return i
    return len(RANGE_BANDS)


def thin(values: list[float], limit: int) -> list[float]:
    """Keep at most `limit` values, evenly spread through the sorted list."""
    ordered = sorted(values)
    if len(ordered) <= limit:
        return ordered
    step = (len(ordered) - 1) / (limit - 1)
    return [ordered[round(i * step)] for i in range(limit)]


def profile(records: Iterable[tuple[str, dict[str, str]]], combat_range: float = 400.0) -> dict:
    samples = []
    shots, hits, hurts, jumps, reversals, lands = [], [], [], [], [], []
    keys_held: Counter[str] = Counter()
    rate = None
    for kind, f in records:
        if kind == "begin":
            rate = num(f, "rate") or rate
        elif kind == "s":
            samples.append(f)
        elif kind == "shot":
            shots.append(f)
        elif kind == "hit":
            hits.append(f)
        elif kind == "hurt":
            hurts.append(f)
        elif kind == "jump":
            jumps.append(f)
        elif kind == "land":
            lands.append(f)
        elif kind == "reverse":
            reversals.append(f)

    combat = [s for s in samples if (num(s, "tr") or math.inf) <= combat_range]
    interval = 1.0 / rate if rate else 0.1
    combat_seconds = len(combat) * interval
    minutes = combat_seconds / 60.0 if combat_seconds > 0 else None
    for s in combat:
        for key in (s.get("keys") or "_").split("+"):
            if key not in ("", "_", "-"):
                keys_held[key] += 1

    ranges = [num(s, "tr") for s in combat]
    ranges = [r for r in ranges if r is not None]
    forward = [abs(v) for v in (num(s, "vf") for s in combat) if v is not None]
    across = [abs(v) for v in (num(s, "vr") for s in combat) if v is not None]
    top_forward = quantile(forward, 0.95) or 1.0
    top_across = quantile(across, 0.95) or 1.0
    p25, p50, p75 = (quantile(ranges, q) for q in (0.25, 0.5, 0.75))

    def mean(values: list[float]) -> float | None:
        return sum(values) / len(values) if values else None

    far = [num(s, "vf") for s in combat if p75 is not None and (num(s, "tr") or 0) >= p75]
    near = [num(s, "vf") for s in combat if p25 is not None and (num(s, "tr") or math.inf) <= p25]
    far = [v for v in far if v is not None]
    near = [v for v in near if v is not None]

    strafing = [v for v in across if v > 3.0]
    legs = [v for v in (num(r, "leg") for r in reversals) if v is not None and 0.1 < v < 30]

    reacting = 0
    hurt_times = [num(h, "t") for h in hurts]
    reverse_times = [num(r, "t") for r in reversals]
    for t in hurt_times:
        if t is not None and any(rt is not None and 0 <= rt - t <= 0.8 for rt in reverse_times):
            reacting += 1

    blocked = [j.get("blocked") for j in jumps if j.get("blocked") in ("true", "false")]
    air = [v for v in (num(l, "air") for l in lands) if v is not None]

    # Aim error: the angle left between the nose and the best-fitting lead
    # (kres); without a shot speed, fall back to the angle off the target.
    def residual(s: dict[str, str]) -> float | None:
        r = num(s, "kres")
        return r if r is not None else num(s, "off")

    off = [v for v in (residual(s) for s in shots) if v is not None]
    leads = []
    for s in shots:
        k, r = num(s, "k"), num(s, "kres")
        if k is not None and r is not None and r < 0.05:
            leads.append(k)

    by_band: dict[int, Counter[int]] = {}
    for s in shots:
        mask = num(s, "wm")
        if mask is None:
            continue
        by_band.setdefault(band(num(s, "tr")), Counter())[int(mask)] += 1
    weapons = []
    edges = (0.0,) + RANGE_BANDS
    for i in range(len(RANGE_BANDS) + 1):
        if i in by_band:
            weapons.append({"from": edges[i], "mask": by_band[i].most_common(1)[0][0]})

    def ratio(a: float | None, b: float) -> float | None:
        return None if a is None or b <= 0 else max(-1.0, min(1.0, a / b))

    result = {
        "version": 1,
        "combatSeconds": round(combat_seconds, 1),
        "shots": len(shots),
        "hits": len(hits),
        "hitRate": round(len(hits) / len(shots), 3) if shots else None,
        "range": {"near": p25, "preferred": p50, "far": p75},
        "closeIn": ratio(mean(far), top_forward),
        "backOff": ratio(mean(near), top_forward),
        "strafeShare": round(len(strafing) / len(across), 3) if across else None,
        "strafe": ratio(quantile(strafing, 0.5), top_across),
        "legs": [round(v, 2) for v in thin(legs, 32)],
        "reverseOnHurt": round(reacting / len(hurts), 3) if hurts else None,
        "jumpsPerMinute": round(len(jumps) / minutes, 2) if minutes else None,
        "jumpBlockedShare": round(blocked.count("true") / len(blocked), 3) if blocked else None,
        "jumpAir": quantile(air, 0.5),
        "fireAngle": quantile(off, 0.75),
        "shotsPerMinute": round(len(shots) / minutes, 1) if minutes else None,
        "leadPattern": [round(v, 2) for v in (quantile(leads, 0.25), quantile(leads, 0.75)) if v is not None],
        "leadMedian": quantile(leads, 0.5),
        "weapons": weapons,
        "keys": {k: round(v / len(combat), 3) for k, v in sorted(keys_held.items())} if combat else {},
    }
    return {k: (round(v, 3) if isinstance(v, float) else v) for k, v in result.items()}


def lua_value(value, indent: str = "") -> str:
    inner = indent + "    "
    if value is None:
        return "nil"
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, (int, float)):
        return repr(round(value, 4)) if isinstance(value, float) else str(value)
    if isinstance(value, str):
        return json.dumps(value)
    if isinstance(value, list):
        if all(not isinstance(v, (dict, list)) for v in value):
            return "{ " + ", ".join(lua_value(v) for v in value) + " }" if value else "{}"
        return "{\n" + "".join(f"{inner}{lua_value(v, inner)},\n" for v in value) + indent + "}"
    if isinstance(value, dict):
        if not value:
            return "{}"
        lines = []
        for key, v in value.items():
            if v is None:
                continue
            name = key if re.fullmatch(r"[A-Za-z_]\w*", key) else f"[{json.dumps(key)}]"
            lines.append(f"{inner}{name} = {lua_value(v, inner)},\n")
        return "{\n" + "".join(lines) + indent + "}"
    raise TypeError(type(value))


def to_lua(prof: dict) -> str:
    return ("-- Behaviour profile from tools/mocap_profile.py; load with exu_habit.\n"
            "return " + lua_value(prof) + "\n")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("logs", nargs="+", help="BZLogger.txt files holding [MOCAP] records")
    parser.add_argument("-o", "--output", help="write the Lua profile here (default: stdout)")
    parser.add_argument("--json", action="store_true", help="print JSON instead of Lua")
    parser.add_argument("--combat-range", type=float, default=400.0)
    args = parser.parse_args(argv)

    records = []
    for path in args.logs:
        with open(path, encoding="utf-8", errors="replace") as handle:
            records.extend(parse(handle.read()))
    if not any(kind == "s" for kind, _ in records):
        print("no [MOCAP] samples found", file=sys.stderr)
        return 1
    prof = profile(records, args.combat_range)
    text = json.dumps(prof, indent=2) + "\n" if args.json else to_lua(prof)
    if args.output:
        with open(args.output, "w", encoding="utf-8", newline="\n") as handle:
            handle.write(text)
    else:
        sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
