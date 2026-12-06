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
"""Generate src/Util/BzrBuildProfile.generated.h from profiles/bzr_*.json.

One profile per executable build exu.json describes (tools/catalog_builds.py).
Each profile names its build's PE time-date stamps and the runtime anchors
that qualify it; catalog-backed anchors resolve against that build's catalog
view. The generated kBuilds[] is in exu.json build order (base first), so
index i here is the same build as EngineAddresses::kBuilds[i].
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path
from typing import Optional

sys.path.insert(0, str(Path(__file__).resolve().parent))
from catalog_builds import builds  # noqa: E402
from qualify_bzr_build import anchor_pattern, load_profile  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]


def cpp_identifier(name: str) -> str:
    cleaned = re.sub(r"[^A-Za-z0-9]+", "_", name).strip("_")
    if not cleaned:
        cleaned = "Anchor"
    if cleaned[0].isdigit():
        cleaned = "_" + cleaned
    return cleaned


def cpp_string(text: str) -> str:
    return text.replace("\\", "\\\\").replace('"', '\\"')


def ordered_profiles(profiles_dir: Path) -> list[tuple[Path, dict, dict, dict]]:
    """(path, profile, catalog view, raw catalog) per build, in exu.json build order."""
    by_version: dict[str, tuple[Path, dict, dict]] = {}
    catalog_paths = set()
    for path in sorted(profiles_dir.glob("bzr_*.json")):
        profile, view = load_profile(path.resolve())
        version = profile.get("version")
        if version in by_version:
            raise ValueError(f"{path.name} and {by_version[version][0].name} both describe build {version!r}")
        by_version[version] = (path, profile, view)
        catalog_paths.add((path.parent / profile["catalog"]).resolve())
    if not by_version:
        raise ValueError(f"no profiles/bzr_*.json under {profiles_dir}")
    if len(catalog_paths) != 1:
        raise ValueError("every build profile must use the same catalog")
    catalog = json.loads(next(iter(catalog_paths)).read_text(encoding="utf-8"))

    ordered = []
    for build in builds(catalog):
        if build["label"] not in by_version:
            raise ValueError(f"exu.json build {build['label']!r} has no profiles/bzr_*.json")
        path, profile, view = by_version.pop(build["label"])
        stamps = [int(stamp, 16) for stamp in profile.get("time_date_stamps", [])]
        if stamps != build["stamps"]:
            raise ValueError(f"{path.name} time_date_stamps do not match exu.json build {build['label']!r}")
        ordered.append((path, profile, view, catalog))
    if by_version:
        raise ValueError(f"profiles describe builds exu.json does not name: {sorted(by_version)}")
    return ordered


def render(profiles_dir: Path) -> str:
    ordered = ordered_profiles(profiles_dir)
    image_bases = {int(profile["image_base"], 0) for _, profile, _, _ in ordered}
    if len(image_bases) != 1:
        raise ValueError("every build profile must share one image_base")
    sources = " + ".join(f"profiles/{path.name}" for path, _, _, _ in ordered)

    lines = [
        "/*",
        " * AUTO-GENERATED FILE. DO NOT EDIT BY HAND.",
        " *",
        f" * Source: {sources} + exu.json",
        " * Regenerate with: python tools/generate_bzr_build_profile.py",
        " */",
        "#pragma once",
        "",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        "namespace ExtraUtilities::BzrBuildProfile",
        "{",
        "\tenum class AnchorMatchMode : uint8_t",
        "\t{",
        "\t\tExpectedVa,",
        "\t\tExecutableContains,",
        "\t\tUniqueExecutable,",
        "\t\tUnported, // never matches: the anchor was not carried to this build",
        "\t};",
        "",
        "\tstruct AnchorSpec",
        "\t{",
        "\t\tconst char* name;",
        "\t\tconst int* pattern;",
        "\t\tsize_t patternSize;",
        "\t\tAnchorMatchMode mode;",
        "\t\tuintptr_t expectedVa;",
        "\t\tbool required;",
        "\t};",
        "",
        "\tstruct AnchorList",
        "\t{",
        "\t\tconst AnchorSpec* data;",
        "\t\tsize_t count;",
        "\t\tconstexpr const AnchorSpec* begin() const noexcept { return data; }",
        "\t\tconstexpr const AnchorSpec* end() const noexcept { return data + count; }",
        "\t};",
        "",
        "\tstruct BuildProfile",
        "\t{",
        "\t\tconst char* profileId;",
        "\t\tconst char* gameVersion;",
        "\t\tAnchorList runtimeAnchors;",
        "\t};",
        "",
        f"\tinline constexpr uintptr_t kImageBase = {next(iter(image_bases)):#010x}u;",
    ]

    mode_map = {
        "expected_va": "AnchorMatchMode::ExpectedVa",
        "executable_contains": "AnchorMatchMode::ExecutableContains",
        "unique_executable": "AnchorMatchMode::UniqueExecutable",
    }
    build_rows = []
    for build_index, (path, profile, view, _) in enumerate(ordered):
        runtime_anchors = [anchor for anchor in profile["anchors"] if anchor.get("runtime_gate")]
        if not runtime_anchors:
            raise ValueError(f"{path.name} has no runtime_gate anchors")
        namespace = "Build_" + re.sub(r"[^A-Za-z0-9]+", "_", profile["version"]).strip("_")
        lines.extend([
            "",
            f"\t// {profile['profile_id']}",
            f"\tnamespace {namespace}",
            "\t{",
            f'\t\tinline constexpr const char* kProfileId = "{cpp_string(profile["profile_id"])}";',
            f'\t\tinline constexpr const char* kGameVersion = "{cpp_string(profile["version"])}";',
            "",
        ])
        anchor_rows = []
        for index, anchor in enumerate(runtime_anchors):
            ident = f"kAnchor{index}_{cpp_identifier(anchor['name'])}"
            required = "true" if anchor.get("required", False) else "false"
            name = cpp_string(anchor["name"])
            if anchor.get("source") == "unported":
                anchor_rows.append(
                    f'\t\t\t{{ "{name}", nullptr, 0, AnchorMatchMode::Unported, 0x00000000u, {required} }}'
                )
                continue
            pattern = anchor_pattern(anchor, view)
            rendered = ", ".join("-1" if value is None else f"0x{value:02X}" for value in pattern)
            lines.append(f"\t\tinline constexpr int {ident}[] = {{ {rendered} }};")
            expected = int(anchor.get("expected_va", "0"), 0)
            mode = mode_map[anchor["match"]]
            anchor_rows.append(
                f'\t\t\t{{ "{name}", {ident}, sizeof({ident}) / sizeof({ident}[0]), '
                f"{mode}, {expected:#010x}u, {required} }}"
            )
        lines.extend([
            "",
            "\t\tinline constexpr AnchorSpec kRuntimeAnchors[] =",
            "\t\t{",
            ",\n".join(anchor_rows),
            "\t\t};",
            "\t}",
        ])
        build_rows.append(
            f"\t\t{{ {namespace}::kProfileId, {namespace}::kGameVersion, "
            f"{{ {namespace}::kRuntimeAnchors, sizeof({namespace}::kRuntimeAnchors) / sizeof(AnchorSpec) }} }}"
        )

    lines.extend([
        "",
        "\t// Same order as EngineAddresses::kBuilds (exu.json: base build first).",
        "\tinline constexpr BuildProfile kBuilds[] =",
        "\t{",
        ",\n".join(build_rows),
        "\t};",
        "\tinline constexpr size_t kBuildCount = sizeof(kBuilds) / sizeof(kBuilds[0]);",
        "}",
        "",
    ])
    return "\n".join(lines)


def main(argv: Optional[list[str]] = None) -> int:
    parser = argparse.ArgumentParser(description="Generate the compiled EXU BZR runtime build profiles.")
    parser.add_argument("--profiles", type=Path, default=ROOT / "profiles", help="Directory of bzr_*.json profiles")
    parser.add_argument("--output", type=Path, default=ROOT / "src" / "Util" / "BzrBuildProfile.generated.h")
    parser.add_argument("--check", action="store_true", help="Fail if the committed generated header is stale")
    args = parser.parse_args(argv)

    try:
        content = render(args.profiles.resolve())
    except Exception as exc:
        print(f"profile generation failed: {exc}", file=sys.stderr)
        return 2

    if args.check:
        if not args.output.exists():
            print(f"generated profile is missing: {args.output}", file=sys.stderr)
            return 1
        existing = args.output.read_text(encoding="utf-8")
        if existing != content:
            print(
                "generated BZR build profile is stale; run "
                "`python tools/generate_bzr_build_profile.py` and commit the result",
                file=sys.stderr,
            )
            return 1
        print("BZR build profile generation check passed")
        return 0

    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(content, encoding="utf-8")
    print(f"Generated {args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
