#!/usr/bin/env python3
# Copyright (C) 2026 GrizzlyOne95
#
# This file is part of Extra Utilities.
#
# Extra Utilities is free software: you can redistribute it and/or modify it
# under the terms of the GNU Lesser General Public License as published by the
# Free Software Foundation, either version 3 of the License, or (at your
# option) any later version.
#
# This program is distributed in the hope that it will be useful, but WITHOUT
# ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
# FOR A PARTICULAR PURPOSE. See the GNU Lesser General Public License for more
# details.
#
# You should have received a copy of the GNU Lesser General Public License
# along with this program. If not, see <http://www.gnu.org/licenses/>.
"""Which executable builds exu.json describes, and its view for each one.

exu.json holds the base build's addresses under "addresses" and names that
build in a top-level "build" block. Other builds are "build_overlays":

    "build": { "label": "2.2.301", "time_date_stamps": ["0x58D9D6CC"] },
    "build_overlays": [
      { "build": { "label": "2.2.302", "time_date_stamps": ["0x...."] },
        "entries": {
          "Lua/setnodevector": { "address": "0x...", "pattern": "..." },
          "Lua/dummynode": null
        } }
    ]

A build is identified by the PE TimeDateStamp of the running executable (the
Steam and GOG 2.2.301 executables share one). An overlay entry replaces the
base entry's fields. An entry the overlay omits, or sets to null, is MISSING on
that build: it never falls through to the base value, so the feature built on
it stands down instead of using a stale address.
"""
from __future__ import annotations

import copy
import re
from typing import Iterable, Optional

ADDRESS_RE = re.compile(r"^0x[0-9A-Fa-f]{8}$")
STAMP_RE = re.compile(r"^0x[0-9A-Fa-f]{1,8}$")


def is_hidden(key: str) -> bool:
    return key.startswith("_") or key.startswith("$")


def address_entries(catalog: dict) -> Iterable[tuple[str, str, dict]]:
    """(group, name, entry) for every base entry that carries an address."""
    addresses = catalog.get("addresses")
    if not isinstance(addresses, dict) or not addresses:
        raise ValueError("exu.json has no 'addresses' object")
    for group, entries in addresses.items():
        if is_hidden(group):
            continue
        if not isinstance(entries, dict):
            raise ValueError(f"catalog group {group!r} is not an object")
        for name, entry in entries.items():
            if is_hidden(name):
                continue
            # "value" entries are structure offsets and constants, not
            # engine addresses; they stay documentation-only.
            if isinstance(entry, dict) and "value" in entry and "address" not in entry:
                continue
            if not isinstance(entry, dict) or "address" not in entry:
                raise ValueError(f"catalog entry {group}.{name} must be an object with an 'address' or a 'value'")
            yield group, name, entry


def parse_build_block(block: object, where: str) -> tuple[str, list[int]]:
    if not isinstance(block, dict):
        raise ValueError(f"{where} needs a 'build' object")
    label = block.get("label")
    stamps = block.get("time_date_stamps")
    if not isinstance(label, str) or not label:
        raise ValueError(f"{where} build needs a label")
    if not isinstance(stamps, list) or not stamps:
        raise ValueError(f"{where} build {label!r} needs at least one time_date_stamp")
    parsed = []
    for stamp in stamps:
        if not isinstance(stamp, str) or not STAMP_RE.match(stamp):
            raise ValueError(f"{where} build {label!r} has a malformed time_date_stamp {stamp!r}")
        parsed.append(int(stamp, 16))
    return label, parsed


def builds(catalog: dict) -> list[dict]:
    """Every build the catalog names, base first, overlays in file order.

    Each item is {"label", "stamps", "overlay"} where overlay is None for the
    base build. Raises ValueError on malformed blocks, duplicate labels, a
    stamp claimed by two builds, or an overlay key the base does not have.
    """
    label, stamps = parse_build_block(catalog.get("build"), "exu.json")
    result = [{"label": label, "stamps": stamps, "overlay": None}]
    base_keys = {f"{group}/{name}" for group, name, _ in address_entries(catalog)}

    overlays = catalog.get("build_overlays", [])
    if not isinstance(overlays, list):
        raise ValueError("exu.json build_overlays must be a list")
    for index, overlay in enumerate(overlays):
        where = f"build_overlays[{index}]"
        if not isinstance(overlay, dict):
            raise ValueError(f"{where} is not an object")
        label, stamps = parse_build_block(overlay.get("build"), where)
        entries = overlay.get("entries")
        if not isinstance(entries, dict):
            raise ValueError(f"{where} needs an 'entries' object")
        for key, value in entries.items():
            if key not in base_keys:
                raise ValueError(f"{where} entry {key!r} is not a base catalog address entry")
            if value is None:
                continue
            if not isinstance(value, dict):
                raise ValueError(f"{where} entry {key!r} must be an object or null")
            address = value.get("address")
            if not isinstance(address, str) or not ADDRESS_RE.match(address):
                raise ValueError(f"{where} entry {key!r} needs an 0xXXXXXXXX address, got {address!r}")
            pattern = value.get("pattern")
            if pattern is not None and not isinstance(pattern, str):
                raise ValueError(f"{where} entry {key!r} pattern must be a string or null")
        result.append({"label": label, "stamps": stamps, "overlay": entries})

    seen_labels: set[str] = set()
    seen_stamps: dict[int, str] = {}
    for build in result:
        if build["label"] in seen_labels:
            raise ValueError(f"build label {build['label']!r} appears twice")
        seen_labels.add(build["label"])
        for stamp in build["stamps"]:
            if stamp in seen_stamps:
                raise ValueError(
                    f"time_date_stamp 0x{stamp:08X} names both {seen_stamps[stamp]!r} and {build['label']!r}"
                )
            seen_stamps[stamp] = build["label"]
    return result


def find_build(catalog: dict, label: str) -> dict:
    for build in builds(catalog):
        if build["label"] == label:
            return build
    raise ValueError(f"exu.json names no build {label!r}")


def build_for_stamp(catalog: dict, stamp: int) -> Optional[dict]:
    for build in builds(catalog):
        if stamp in build["stamps"]:
            return build
    return None


def catalog_view(catalog: dict, label: str) -> dict:
    """The catalog as it applies to one build.

    The base build's view is the catalog itself (a copy). An overlay build's
    view keeps each listed entry with the overlay's fields merged over the base
    entry and drops every address entry the overlay omits or sets to null.
    "value" entries (offsets, constants) are not build addresses and stay.
    """
    build = find_build(catalog, label)
    view = copy.deepcopy(catalog)
    view.pop("build_overlays", None)
    overlay = build["overlay"]
    if overlay is None:
        return view
    view["build"] = {"label": build["label"], "time_date_stamps": [f"0x{s:08X}" for s in build["stamps"]]}
    for group, name, _ in list(address_entries(catalog)):
        value = overlay.get(f"{group}/{name}")
        if value is None:
            del view["addresses"][group][name]
        else:
            view["addresses"][group][name].update(value)
    return view


def build_table(catalog: dict, label: str) -> list[tuple[str, str, Optional[int]]]:
    """(group, name, address or None) for every base entry, in catalog order."""
    build = find_build(catalog, label)
    overlay = build["overlay"]
    rows = []
    for group, name, entry in address_entries(catalog):
        if overlay is None:
            source = entry
        else:
            source = overlay.get(f"{group}/{name}")
        address: Optional[int] = None
        if source is not None:
            text = source["address"]
            if not isinstance(text, str) or not ADDRESS_RE.match(text):
                raise ValueError(f"catalog entry {group}.{name} needs an 0xXXXXXXXX address, got {text!r}")
            address = int(text, 16)
        rows.append((group, name, address))
    return rows


# How many missing entry names a summary lists before "and N more". The
# runtime log (BuildValidation::LogIncompleteBuild) uses the same cap.
MISSING_LIST_CAP = 10


def missing_entries(catalog: dict, label: str) -> list[str]:
    """"Group::Name" for every entry the build has no address for."""
    return [f"{group}::{name}" for group, name, address in build_table(catalog, label) if address is None]


def missing_summary(label: str, missing: list[str]) -> str:
    """One line, identical to the line EXU logs at Init for that build."""
    shown = ", ".join(missing[:MISSING_LIST_CAP])
    more = f" and {len(missing) - MISSING_LIST_CAP} more" if len(missing) > MISSING_LIST_CAP else ""
    return f"build {label} is unsupported: {len(missing)} engine address(es) missing: {shown}{more}"


def incomplete_builds(catalog: dict) -> list[tuple[str, list[str]]]:
    """(label, missing names) for every build that lacks at least one entry."""
    result = []
    for build in builds(catalog):
        missing = missing_entries(catalog, build["label"])
        if missing:
            result.append((build["label"], missing))
    return result
