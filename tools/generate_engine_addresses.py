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
"""Generate src/Util/EngineAddresses.generated.h from exu.json.

exu.json is the single source of truth for BZR engine addresses. Every
catalog entry becomes `ExtraUtilities::EngineAddresses::<Group>::<Name>`, and
feature code uses those names instead of raw literals
(tools/validate_hardening.py rejects engine-range literals anywhere else in
src/).

exu.json can describe more than one executable build (see
tools/catalog_builds.py). The header holds one address table per build plus
the PE time-date stamps that identify it, and each name is a const reference
into the active table, which src/Util/EngineBuildSelection.cpp fills from the
running executable's stamp before any other static initializer runs. An entry
the selected build does not have reads as 0; an unknown executable leaves the
whole table 0.
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path
from typing import Optional

sys.path.insert(0, str(Path(__file__).resolve().parent))
from catalog_builds import (  # noqa: E402
    address_entries,
    build_table,
    builds,
    incomplete_builds,
    missing_summary,
)

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_CATALOG = ROOT / "exu.json"
DEFAULT_OUTPUT = ROOT / "src" / "Util" / "EngineAddresses.generated.h"

IDENTIFIER_RE = re.compile(r"^[A-Za-z_][A-Za-z0-9_]*$")

# Names a catalog key may not take, because the generated identifier would not
# compile or would shadow something every translation unit sees.
RESERVED = {
    "alignas", "alignof", "asm", "auto", "bool", "break", "case", "catch", "char", "class", "const",
    "constexpr", "continue", "default", "delete", "do", "double", "else", "enum", "explicit", "export",
    "extern", "false", "float", "for", "friend", "goto", "if", "inline", "int", "long", "mutable",
    "namespace", "new", "noexcept", "nullptr", "operator", "private", "protected", "public", "register",
    "return", "short", "signed", "sizeof", "static", "struct", "switch", "template", "this", "throw",
    "true", "try", "typedef", "typename", "union", "unsigned", "using", "virtual", "void", "volatile",
    "while", "uintptr_t", "std",
    # Names the generated header itself uses inside the namespace.
    "BuildAddresses", "Builds", "kBuilds", "kBuildCount", "kEntryCount", "kCatalogVersion", "g_activeTable",
}


def check_identifier(kind: str, value: str) -> None:
    if not IDENTIFIER_RE.match(value) or value in RESERVED:
        raise ValueError(f"catalog {kind} {value!r} is not usable as a C++ identifier")


def comment_text(text: object) -> str:
    # Single line, and nothing that could close or nest a comment.
    return " ".join(str(text).split()).replace("*/", "* /").replace("/*", "/ *")


def build_ident(index: int, label: str) -> str:
    return f"k{index}_" + re.sub(r"[^A-Za-z0-9]+", "_", label).strip("_")


def render(catalog_path: Path) -> str:
    catalog = json.loads(catalog_path.read_text(encoding="utf-8"))
    target = catalog.get("target", {})
    version = target.get("version")
    if not isinstance(version, str) or not version:
        raise ValueError("exu.json target.version is missing")

    all_builds = builds(catalog)
    if all_builds[0]["label"] != version:
        raise ValueError(f"exu.json build.label {all_builds[0]['label']!r} must equal target.version {version!r}")

    entries = list(address_entries(catalog))
    if not entries:
        raise ValueError("exu.json has no address entries")

    # Validate names and group contiguity before emitting anything.
    seen_groups: list[str] = []
    seen_names: set[tuple[str, str]] = set()
    for group, name, _ in entries:
        check_identifier("group", group)
        check_identifier("entry", name)
        if (group, name) in seen_names:
            raise ValueError(f"duplicate catalog entry {group}.{name}")
        seen_names.add((group, name))
        if not seen_groups or seen_groups[-1] != group:
            if group in seen_groups:
                raise ValueError(f"duplicate catalog group {group!r}")
            seen_groups.append(group)

    total = len(entries)
    lines = [
        "/*",
        " * AUTO-GENERATED FILE. DO NOT EDIT BY HAND.",
        " *",
        " * Source: exu.json",
        " * Regenerate with: python tools/generate_engine_addresses.py",
        " */",
        "#pragma once",
        "",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        "// Engine virtual addresses for every BZR x86 build exu.json describes.",
        "//",
        "// Each name below is a const reference into g_activeTable, the table of",
        "// the running executable's build. src/Util/EngineBuildSelection.cpp fills",
        "// it from the executable's PE time-date stamp in a library-level static",
        "// initializer, before any EXU static initializer reads it. An entry the",
        "// selected build does not have reads as 0, and an unknown executable",
        "// leaves every entry 0. The values are only valid once the runtime build",
        "// gate (BuildValidation / RuntimeGate) has accepted the executable; code",
        "// that reads, calls or patches them must stay behind that gate and treat",
        "// 0 as missing. tools/validate_hardening.py rejects engine-range literals",
        "// anywhere else in src/.",
        "namespace ExtraUtilities::EngineAddresses",
        "{",
        f'\tinline constexpr const char* kCatalogVersion = "{version}";',
        f"\tinline constexpr unsigned kEntryCount = {total}u;",
        "",
        "\tstruct BuildAddresses",
        "\t{",
        "\t\tconst char* label;",
        "\t\tconst uint32_t* stamps;",
        "\t\tsize_t stampCount;",
        "\t\tconst uintptr_t* table; // kEntryCount entries, 0 = missing on this build",
        "\t\tunsigned present;",
        "\t\t// A build is only supported when every entry is present: feature code",
        "\t\t// calls and dereferences addresses directly, so a partial table fails",
        "\t\t// closed as a whole. missing lists the absent entries for the Init log.",
        "\t\tbool complete;",
        "\t\tconst char* const* missing;",
        "\t\tsize_t missingCount;",
        "\t};",
        "",
        "\tnamespace Builds",
        "\t{",
    ]

    build_rows = []
    for index, build in enumerate(all_builds):
        ident = build_ident(index, build["label"])
        table = build_table(catalog, build["label"])
        present = sum(1 for _, _, address in table if address is not None)
        stamps = ", ".join(f"0x{stamp:08X}u" for stamp in build["stamps"])
        kind = "base build" if build["overlay"] is None else "overlay"
        lines.append(f"\t\t// {comment_text(build['label'])} ({kind}): {present} of {total} entries")
        lines.append(f"\t\tinline constexpr uint32_t {ident}_Stamps[] = {{ {stamps} }};")
        lines.append(f"\t\tinline constexpr uintptr_t {ident}_Table[kEntryCount] =")
        lines.append("\t\t{")
        for group, name, address in table:
            value = 0 if address is None else address
            lines.append(f"\t\t\t0x{value:08X}u, // {group}::{name}")
        lines.append("\t\t};")
        missing = [f"{group}::{name}" for group, name, address in table if address is None]
        if missing:
            lines.append(f"\t\tinline constexpr const char* {ident}_Missing[] =")
            lines.append("\t\t{")
            lines.extend(f'\t\t\t"{name}",' for name in missing)
            lines.append("\t\t};")
            missing_ref = f"Builds::{ident}_Missing, {len(missing)}u"
        else:
            missing_ref = "nullptr, 0u"
        lines.append("")
        label = build["label"].replace("\\", "\\\\").replace('"', '\\"')
        build_rows.append(
            f'\t\t{{ "{label}", Builds::{ident}_Stamps, sizeof(Builds::{ident}_Stamps) / sizeof(uint32_t), '
            f"Builds::{ident}_Table, {present}u, {'false' if missing else 'true'}, {missing_ref} }}"
        )
    if lines[-1] == "":
        lines.pop()

    lines.extend([
        "\t}",
        "",
        "\t// Base build first, then exu.json build_overlays in file order.",
        "\tinline constexpr BuildAddresses kBuilds[] =",
        "\t{",
        ",\n".join(build_rows),
        "\t};",
        "\tinline constexpr size_t kBuildCount = sizeof(kBuilds) / sizeof(kBuilds[0]);",
        "",
        "\t// The running executable's table; all 0 until a build is selected.",
        "\tinline uintptr_t g_activeTable[kEntryCount] = {};",
    ])

    index = 0
    current = None
    for group, name, entry in entries:
        if group != current:
            if current is not None:
                lines.append("\t}")
            lines.extend(["", f"\tnamespace {group}", "\t{"])
            current = group
        kind = entry.get("type")
        if kind:
            lines.append(f"\t\t// {comment_text(kind)}")
        lines.append(f"\t\tinline const uintptr_t& {name} = g_activeTable[{index}];")
        index += 1
    lines.extend(["\t}", "}", ""])
    return "\n".join(lines)


def main(argv: Optional[list[str]] = None) -> int:
    parser = argparse.ArgumentParser(description="Generate the EXU engine-address header from exu.json.")
    parser.add_argument("--catalog", type=Path, default=DEFAULT_CATALOG)
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT)
    parser.add_argument("--check", action="store_true", help="Fail if the committed generated header is stale")
    args = parser.parse_args(argv)

    try:
        content = render(args.catalog.resolve())
        for label, missing in incomplete_builds(json.loads(args.catalog.resolve().read_text(encoding="utf-8"))):
            print(missing_summary(label, missing))
    except (OSError, ValueError, json.JSONDecodeError) as exc:
        print(f"engine address generation failed: {exc}", file=sys.stderr)
        return 2

    if args.check:
        if not args.output.exists():
            print(f"generated engine address header is missing: {args.output}", file=sys.stderr)
            return 1
        existing = args.output.read_text(encoding="utf-8")
        if existing != content:
            print(
                "generated engine address header is stale; run "
                "`python tools/generate_engine_addresses.py` and commit the result",
                file=sys.stderr,
            )
            return 1
        print("Engine address header generation check passed")
        return 0

    args.output.parent.mkdir(parents=True, exist_ok=True)
    # newline="\n" keeps the committed bytes identical on Windows and Linux.
    with args.output.open("w", encoding="utf-8", newline="\n") as handle:
        handle.write(content)
    print(f"Generated {args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
