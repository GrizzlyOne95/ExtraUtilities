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
"""Port the exu.json address catalog from one BZR executable build to another.

    python tools/port_exu_build.py <old exe> <new exe> --label 2.2.302 --write

The old executable must be a build exu.json already describes (matched by PE
time-date stamp). Every catalog signature is checked against both executables
with qualify_bzr_build.py. An entry is carried to the new build only when its
signature MATCHes the old executable at the catalogued address and is unique in
the new one (MATCH or RELOCATED); everything else, including address-only
entries that have no signature, becomes null, which EXU reads as missing on
that build. The build profile's anchors are moved the same way; an anchor that
cannot be moved is written as "unported" and never matches, so a required one
keeps the new build unsupported until someone re-derives it.

Without --write the overlay is only reported (and written to --overlay-output
when given), which is how to dry-run the tool, e.g. on the same executable twice.
With --write it is stored in exu.json build_overlays (replacing an overlay with
the same label) and profiles/bzr_<label>.json is written; then regenerate both
headers and run CI.
"""
from __future__ import annotations

import argparse
import copy
import json
import re
import struct
import sys
from pathlib import Path
from typing import Optional

sys.path.insert(0, str(Path(__file__).resolve().parent))
from catalog_builds import build_for_stamp, builds, catalog_view  # noqa: E402
from qualify_bzr_build import (  # noqa: E402
    PEImage,
    anchor_pattern,
    catalog_pattern_entries,
    find_address_operand,
    get_windows_file_version,
    parse_ida_pattern,
    qualify_anchor,
    qualify_catalog_entry,
    steamstub_message,
    walk_catalog_entries,
)

ROOT = Path(__file__).resolve().parents[1]


def format_pattern(pattern: list[Optional[int]]) -> str:
    return " ".join("??" if value is None else f"{value:02X}" for value in pattern)


def entry_key(dotted: str) -> str:
    group, name = dotted.split(".", 1)
    return f"{group}/{name}"


def port_entry(old: PEImage, new: PEImage, name: str, entry: dict) -> tuple[Optional[dict], str]:
    """(overlay value or None, reason) for one patterned catalog entry."""
    old_result = qualify_catalog_entry(old, name, entry)
    if old_result["state"] != "MATCH":
        return None, f"old executable does not agree ({old_result['state']})"
    new_result = qualify_catalog_entry(new, name, entry)
    state = new_result["state"]
    if state == "MATCH":
        return {"address": entry["address"], "pattern": entry["pattern"]}, "matched"
    if state != "RELOCATED" or new_result["relocated_to"] is None:
        return None, f"new executable: {state}"

    address = new_result["relocated_to"]
    pattern_text = entry["pattern"]
    if entry.get("pattern_kind") == "reference":
        # The reference pattern embeds the old address; carry it with the new one.
        pattern = parse_ida_pattern(pattern_text)
        operand = find_address_operand(pattern, int(entry["address"], 16))
        if operand is None:
            return None, "reference pattern lost its address operand"
        pattern[operand:operand + 4] = list(struct.pack("<I", address))
        pattern_text = format_pattern(pattern)
    return {"address": f"0x{address:08X}", "pattern": pattern_text}, "relocated"


def port_catalog(old: PEImage, new: PEImage, old_view: dict, base_catalog: dict) -> tuple[dict, list[tuple[str, str]]]:
    """Overlay entries for every base address entry, plus (key, reason) rows."""
    patterned, _ = catalog_pattern_entries(old_view)
    patterned_by_name = dict(patterned)
    in_old_view = dict(walk_catalog_entries(old_view.get("addresses", {})))
    entries: dict[str, Optional[dict]] = {}
    report: list[tuple[str, str]] = []
    for dotted, entry in walk_catalog_entries(base_catalog.get("addresses", {})):
        if not isinstance(entry.get("address"), str):
            continue
        key = entry_key(dotted)
        if dotted in patterned_by_name:
            value, reason = port_entry(old, new, dotted, patterned_by_name[dotted])
        elif dotted in in_old_view:
            value, reason = None, "no signature (address-only entry)"
        else:
            value, reason = None, "missing on the old build"
        entries[key] = value
        report.append((key, reason))
    return entries, report


def find_profile(profiles_dir: Path, label: str) -> tuple[Path, dict]:
    for path in sorted(profiles_dir.glob("bzr_*.json")):
        profile = json.loads(path.read_text(encoding="utf-8"))
        if profile.get("version") == label:
            return path, profile
    raise ValueError(f"no profiles/bzr_*.json describes build {label!r}")


def unported(anchor: dict, reason: str) -> dict:
    moved = copy.deepcopy(anchor)
    moved["source"] = "unported"
    moved["unported_reason"] = reason
    moved.pop("expected_va", None)
    return moved


def port_profile(
    old_profile: dict, old_view: dict, new: PEImage, entries: dict, label: str
) -> tuple[dict, list[tuple[str, str]]]:
    profile = copy.deepcopy(old_profile)
    profile["profile_id"] = f"bzr-{label}"
    profile["version"] = label
    profile["time_date_stamps"] = [f"0x{new.timestamp:08X}"]
    report: list[tuple[str, str]] = []
    anchors = []
    for anchor in old_profile["anchors"]:
        name = anchor["name"]
        source = anchor.get("source")
        if source == "catalog":
            value = entries.get(entry_key(anchor["catalog_path"]))
            if value is None:
                anchors.append(unported(anchor, "catalog entry not carried"))
                report.append((name, "UNPORTED (catalog entry not carried)"))
                continue
            moved = copy.deepcopy(anchor)
            if moved.get("match") == "expected_va":
                moved["expected_va"] = value["address"]
            anchors.append(moved)
            report.append((name, "carried with its catalog entry"))
        elif source == "inline":
            pattern = anchor_pattern(anchor, old_view)
            matches = new.find_pattern(pattern, executable_only=True)
            moved = copy.deepcopy(anchor)
            if anchor.get("match") == "expected_va":
                if len(matches) != 1:
                    anchors.append(unported(anchor, f"{len(matches)} matches in the new executable"))
                    report.append((name, f"UNPORTED ({len(matches)} matches)"))
                    continue
                moved["expected_va"] = f"0x{matches[0]:08X}"
            else:
                state = qualify_anchor(new, anchor, old_view)["state"]
                if state != "MATCH":
                    anchors.append(unported(anchor, f"{state} in the new executable"))
                    report.append((name, f"UNPORTED ({state})"))
                    continue
            anchors.append(moved)
            report.append((name, "carried (inline pattern)"))
        else:
            anchors.append(copy.deepcopy(anchor))
            report.append((name, "UNPORTED (already unported on the old build)"))
    profile["anchors"] = anchors
    return profile, report


def dump_json(data: dict, crlf: bool) -> str:
    text = json.dumps(data, indent=2, ensure_ascii=False) + "\n"
    return text.replace("\n", "\r\n") if crlf else text


def write_json(path: Path, data: dict, like: Optional[Path] = None) -> None:
    crlf = False
    probe = like if like is not None else path
    if probe.exists():
        crlf = b"\r\n" in probe.read_bytes()
    path.write_bytes(dump_json(data, crlf).encode("utf-8"))


def main(argv: Optional[list[str]] = None) -> int:
    parser = argparse.ArgumentParser(description="Port exu.json addresses from one BZR executable build to another.")
    parser.add_argument("old_exe", type=Path, help="Executable of a build exu.json already describes")
    parser.add_argument("new_exe", type=Path, help="Executable of the new build")
    parser.add_argument("--label", help="Label for the new build (default: its file version)")
    parser.add_argument("--catalog", type=Path, default=ROOT / "exu.json")
    parser.add_argument("--profiles", type=Path, default=ROOT / "profiles")
    parser.add_argument("--overlay-output", type=Path, help="Also write the overlay JSON here")
    parser.add_argument("--write", action="store_true", help="Store the overlay in exu.json and write the new profile")
    parser.add_argument("--verbose", action="store_true", help="List every entry, not only the ones that were not carried")
    args = parser.parse_args(argv)

    try:
        catalog = json.loads(args.catalog.read_text(encoding="utf-8"))
        old = PEImage.load(args.old_exe.resolve())
        new = PEImage.load(args.new_exe.resolve())
        for image in (old, new):
            if image.steamstub_packed:
                print(steamstub_message(image.path), end="", file=sys.stderr)
                return 3
        old_build = build_for_stamp(catalog, old.timestamp)
        if old_build is None:
            raise ValueError(f"exu.json names no build with the old executable's stamp 0x{old.timestamp:08X}")
        label = args.label or get_windows_file_version(new.path) or f"stamp-{new.timestamp:08X}"
        if not re.match(r"^[A-Za-z0-9][A-Za-z0-9._-]*$", label):
            raise ValueError(f"build label {label!r} must be letters, digits, '.', '_' or '-'")

        old_view = catalog_view(catalog, old_build["label"])
        entries, entry_report = port_catalog(old, new, old_view, catalog)
        old_profile_path, old_profile = find_profile(args.profiles, old_build["label"])
        profile, anchor_report = port_profile(old_profile, old_view, new, entries, label)
    except (OSError, ValueError, KeyError, json.JSONDecodeError) as exc:
        print(f"port failed: {exc}", file=sys.stderr)
        return 2

    overlay = {
        "build": {"label": label, "time_date_stamps": [f"0x{new.timestamp:08X}"]},
        "entries": entries,
    }
    carried = sum(1 for value in entries.values() if value is not None)
    relocated = sum(1 for _, reason in entry_report if reason == "relocated")
    print(f"EXU build port: {old_build['label']} (0x{old.timestamp:08X}) -> {label} (0x{new.timestamp:08X})")
    print(f"Entries carried: {carried} of {len(entries)} ({relocated} relocated); null: {len(entries) - carried}")
    for key, reason in entry_report:
        if args.verbose or reason not in ("matched", "relocated"):
            print(f"  {key}: {reason}")
    unported_required = [
        anchor["name"] for anchor in profile["anchors"]
        if anchor.get("source") == "unported" and anchor.get("required")
    ]
    print(f"Profile anchors ({old_profile_path.name} -> bzr_{label}.json):")
    for name, reason in anchor_report:
        if args.verbose or reason.startswith("UNPORTED"):
            print(f"  {name}: {reason}")
    if unported_required:
        print(f"Required anchors not carried ({len(unported_required)}): the build stays unsupported until they are re-derived.")

    if args.overlay_output is not None:
        write_json(args.overlay_output, overlay, like=args.catalog)
        print(f"Overlay written to: {args.overlay_output}")

    if args.write:
        known = build_for_stamp(catalog, new.timestamp)
        if known is not None and known["label"] != label:
            print(f"port failed: exu.json already names stamp 0x{new.timestamp:08X} as build {known['label']!r}", file=sys.stderr)
            return 2
        if known is not None and known["overlay"] is None:
            print("port failed: the new executable is the base build; nothing to write", file=sys.stderr)
            return 2
        overlays = [o for o in catalog.get("build_overlays", []) if o.get("build", {}).get("label") != label]
        overlays.append(overlay)
        catalog["build_overlays"] = overlays
        try:
            builds(catalog)  # validates the result before anything is written
        except ValueError as exc:
            print(f"port failed: {exc}", file=sys.stderr)
            return 2
        write_json(args.catalog, catalog)
        profile_path = args.profiles / f"bzr_{label}.json"
        write_json(profile_path, profile, like=old_profile_path)
        print(f"Wrote overlay {label!r} to {args.catalog} and {profile_path}.")
        print("Next: python tools/generate_engine_addresses.py && python tools/generate_bzr_build_profile.py, then CI.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
