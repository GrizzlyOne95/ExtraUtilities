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
"""Tests for multi-build catalogs: exu.json build_overlays, both header
generators (including --check on the committed headers) and port_exu_build.py."""
from __future__ import annotations

import contextlib
import copy
import io
import json
import shutil
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import catalog_builds as cb  # noqa: E402
import generate_bzr_build_profile as gp  # noqa: E402
import generate_engine_addresses as ge  # noqa: E402
import port_exu_build as port  # noqa: E402
from test_bzr_qualification import build_pe  # noqa: E402

BASE_STAMP = 0x58D9D6CC
NEW_STAMP = 0x60000000


def base_catalog() -> dict:
    return {
        "target": {"version": "1.0", "architecture": "x86"},
        "build": {"label": "1.0", "time_date_stamps": [f"0x{BASE_STAMP:08X}"]},
        "addresses": {
            "Test": {
                "Code": {"address": "0x00401010", "pattern": "AA BB CC DD EE", "pattern_kind": "code"},
                "Ref": {"address": "0x00402000", "pattern": "A1 00 20 40 00 C3", "pattern_kind": "reference"},
                "Gone": {"address": "0x00401080", "pattern": "11 22 33 44 55", "pattern_kind": "code"},
                "Data": {"address": "0x00403000", "pattern": None},
                "Offset": {"value": "0x10"},
            }
        },
    }


def with_overlay(catalog: dict, entries: dict, label: str = "2.0", stamp: int = NEW_STAMP) -> dict:
    result = copy.deepcopy(catalog)
    result["build_overlays"] = [
        {"build": {"label": label, "time_date_stamps": [f"0x{stamp:08X}"]}, "entries": entries}
    ]
    return result


def profile_for(label: str, stamp: int, anchors: list) -> dict:
    return {
        "schema_version": 1,
        "profile_id": f"bzr-{label}",
        "version": label,
        "architecture": "x86",
        "image_base": "0x00400000",
        "time_date_stamps": [f"0x{stamp:08X}"],
        "catalog": "../exu.json",
        "anchors": anchors,
    }


CODE_ANCHOR = {
    "name": "Test code",
    "source": "catalog",
    "catalog_path": "Test.Code",
    "match": "expected_va",
    "expected_va": "0x00401010",
    "required": True,
    "runtime_gate": True,
}
GONE_ANCHOR = dict(CODE_ANCHOR, name="Test gone", catalog_path="Test.Gone", expected_va="0x00401080", required=False)


def write_tree(root: Path, catalog: dict, profiles: list) -> None:
    (root / "profiles").mkdir()
    (root / "exu.json").write_text(json.dumps(catalog, indent=2), encoding="utf-8")
    for profile in profiles:
        (root / "profiles" / f"bzr_{profile['version']}.json").write_text(json.dumps(profile, indent=2), encoding="utf-8")


def exe_bytes(text: bytes, stamp: int) -> bytes:
    data = bytearray(build_pe(text))
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    struct.pack_into("<I", data, pe + 8, stamp)
    return bytes(data)


class CatalogBuildTests(unittest.TestCase):
    def test_base_only(self):
        builds = cb.builds(base_catalog())
        self.assertEqual([(b["label"], b["stamps"]) for b in builds], [("1.0", [BASE_STAMP])])
        self.assertEqual(cb.build_for_stamp(base_catalog(), BASE_STAMP)["label"], "1.0")
        self.assertIsNone(cb.build_for_stamp(base_catalog(), 0x1234))

    def test_overlay_view_and_table(self):
        catalog = with_overlay(base_catalog(), {
            "Test/Code": {"address": "0x00401040"},
            "Test/Ref": None,
        })
        view = cb.catalog_view(catalog, "2.0")
        entries = view["addresses"]["Test"]
        self.assertEqual(entries["Code"]["address"], "0x00401040")
        self.assertEqual(entries["Code"]["pattern"], "AA BB CC DD EE")  # merged over the base entry
        self.assertNotIn("Ref", entries)   # null: missing
        self.assertNotIn("Gone", entries)  # omitted: missing, never the base value
        self.assertIn("Offset", entries)   # value entries are not build addresses
        self.assertNotIn("build_overlays", view)

        table = cb.build_table(catalog, "2.0")
        self.assertEqual(table, [
            ("Test", "Code", 0x00401040), ("Test", "Ref", None), ("Test", "Gone", None), ("Test", "Data", None),
        ])
        self.assertEqual(cb.build_table(catalog, "1.0")[0], ("Test", "Code", 0x00401010))

    def test_rejects_bad_overlays(self):
        cases = {
            "unknown key": with_overlay(base_catalog(), {"Test/Nope": None}),
            "bad address": with_overlay(base_catalog(), {"Test/Code": {"address": "401040"}}),
            "shared stamp": with_overlay(base_catalog(), {}, stamp=BASE_STAMP),
            "duplicate label": with_overlay(base_catalog(), {}, label="1.0"),
        }
        for name, catalog in cases.items():
            with self.subTest(name), self.assertRaises(ValueError):
                cb.builds(catalog)
        missing_build = base_catalog()
        del missing_build["build"]
        with self.assertRaises(ValueError):
            cb.builds(missing_build)


class EngineAddressGeneratorTests(unittest.TestCase):
    def render(self, catalog: dict) -> str:
        with tempfile.TemporaryDirectory() as td:
            path = Path(td) / "exu.json"
            path.write_text(json.dumps(catalog), encoding="utf-8")
            return ge.render(path)

    def test_overlay_table_has_zero_for_missing(self):
        header = self.render(with_overlay(base_catalog(), {"Test/Code": {"address": "0x00401040"}}))
        base_table = header.split("k0_1_0_Table")[1].split("};")[0]
        overlay_table = header.split("k1_2_0_Table")[1].split("};")[0]
        self.assertIn("0x00401010u, // Test::Code", base_table)
        self.assertIn("0x00401040u, // Test::Code", overlay_table)
        self.assertIn("0x00000000u, // Test::Ref", overlay_table)
        self.assertIn("0x00000000u, // Test::Gone", overlay_table)
        self.assertIn(f"0x{NEW_STAMP:08X}u", header)
        self.assertIn('{ "2.0", Builds::k1_2_0_Stamps, sizeof(Builds::k1_2_0_Stamps) / sizeof(uint32_t), '
                      "Builds::k1_2_0_Table, 1u, false, Builds::k1_2_0_Missing, 3u }", header)
        self.assertIn("Builds::k0_1_0_Table, 4u, true, nullptr, 0u }", header)
        self.assertIn('"Test::Gone",', header.split("k1_2_0_Missing[]")[1])
        self.assertIn("inline const uintptr_t& Code = g_activeTable[0];", header)
        self.assertIn("inline const uintptr_t& Data = g_activeTable[3];", header)
        self.assertNotIn("Offset", header)

    def test_label_must_match_target(self):
        catalog = base_catalog()
        catalog["build"]["label"] = "other"
        with self.assertRaises(ValueError):
            self.render(catalog)

    def test_committed_headers_are_current(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            self.assertEqual(ge.main(["--check"]), 0)
            self.assertEqual(gp.main(["--check"]), 0)

    def test_check_detects_stale_header(self):
        with tempfile.TemporaryDirectory() as td:
            stale = Path(td) / "EngineAddresses.generated.h"
            stale.write_text("// stale\n", encoding="utf-8")
            err = io.StringIO()
            with contextlib.redirect_stderr(err):
                self.assertEqual(ge.main(["--check", "--output", str(stale)]), 1)


class MissingSummaryTests(unittest.TestCase):
    def test_summary_matches_runtime_format(self):
        names = [f"A::n{i}" for i in range(12)]
        self.assertEqual(
            cb.missing_summary("x", names),
            "build x is unsupported: 12 engine address(es) missing: "
            + ", ".join(names[:10]) + " and 2 more",
        )
        self.assertEqual(cb.missing_summary("y", ["B::c"]), "build y is unsupported: 1 engine address(es) missing: B::c")

    def test_generator_prints_incomplete_builds(self):
        catalog = with_overlay(base_catalog(), {"Test/Code": {"address": "0x00401040"}})
        self.assertEqual(cb.incomplete_builds(catalog), [("2.0", ["Test::Ref", "Test::Gone", "Test::Data"])])
        self.assertEqual(cb.incomplete_builds(base_catalog()), [])
        with tempfile.TemporaryDirectory() as td:
            path = Path(td) / "exu.json"
            path.write_text(json.dumps(catalog), encoding="utf-8")
            out = Path(td) / "out.h"
            buffer = io.StringIO()
            with contextlib.redirect_stdout(buffer):
                self.assertEqual(ge.main(["--catalog", str(path), "--output", str(out)]), 0)
                self.assertEqual(ge.main(["--catalog", str(path), "--output", str(out), "--check"]), 0)
        self.assertEqual(buffer.getvalue().count(
            "build 2.0 is unsupported: 3 engine address(es) missing: Test::Ref, Test::Gone, Test::Data"), 2)


class OpenShimFallbackTests(unittest.TestCase):
    REPORT = "\n".join([
        "# patches.json port report", "",
        "| status | section | name | old | new | note |", "|---|---|---|---|---|---|",
        "| CONFLICT | extra | 0x00402000 | 0x00402000 | 0x00402100 | refs disagree |",
        "| OK | patches | Something | 0x00401234 | 0x00401234 | code |",
        "| OK | extra | 0x00403000 | 0x00403000 | 0x00403010 | data refs 3/3 |",
        "| WEAK | extra | 0x00401080 | 0x00401080 | 0x00401090 | one window |",
    ])

    def test_report_parsed_by_column_extra_rows_only(self):
        rows = port.parse_openshim_report(self.REPORT)
        self.assertEqual(rows, {
            0x00402000: ("CONFLICT", 0x00402100, "refs disagree"),
            0x00403000: ("OK", 0x00403010, "data refs 3/3"),
            0x00401080: ("WEAK", 0x00401090, "one window"),
        })

    def test_only_ok_is_accepted(self):
        catalog = base_catalog()
        entries = {"Test/Code": {"address": "0x00401010", "pattern": "AA BB CC DD EE"},
                   "Test/Ref": None, "Test/Gone": None, "Test/Data": None}
        report = [("Test/Code", "matched"), ("Test/Ref", "new executable: MISSING"),
                  ("Test/Gone", "new executable: AMBIGUOUS"), ("Test/Data", "no signature (address-only entry)")]
        image = port.PEImage.load  # replaced below; the porter is stubbed
        original = port.run_openshim_porter
        seen = {}

        def fake(openshim, old, new, addresses):
            seen["addresses"] = sorted(addresses)
            return port.parse_openshim_report(self.REPORT)
        port.run_openshim_porter = fake
        try:
            with tempfile.TemporaryDirectory() as td:
                exe = Path(td) / "new.exe"
                exe.write_bytes(exe_bytes(b"\x90" * 0x200, NEW_STAMP))
                new = image(exe)
                result = port.apply_openshim_fallback(Path(td), new, new, catalog, entries, report)
        finally:
            port.run_openshim_porter = original
        # MISSING signatures are not retried; address-only and ambiguous are.
        self.assertEqual(seen["addresses"], [0x00401080, 0x00403000])
        self.assertEqual(entries["Test/Data"], {"address": "0x00403010", "pattern": None})
        self.assertIsNone(entries["Test/Gone"])  # WEAK is never accepted
        self.assertIsNone(entries["Test/Ref"])
        reasons = dict(result)
        self.assertEqual(reasons["Test/Data"], "openshim OK (data refs 3/3)")
        self.assertIn("openshim WEAK", reasons["Test/Gone"])


class ProfileGeneratorTests(unittest.TestCase):
    def test_profiles_follow_catalog_build_order(self):
        catalog = with_overlay(base_catalog(), {"Test/Code": {"address": "0x00401040"}})
        moved = dict(CODE_ANCHOR, expected_va="0x00401040")
        unported = dict(GONE_ANCHOR, source="unported", required=True)
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            write_tree(root, catalog, [
                profile_for("2.0", NEW_STAMP, [moved, unported]),
                profile_for("1.0", BASE_STAMP, [CODE_ANCHOR]),
            ])
            header = gp.render(root / "profiles")
        self.assertLess(header.index("namespace Build_1_0"), header.index("namespace Build_2_0"))
        self.assertIn("AnchorMatchMode::ExpectedVa, 0x00401040u, true", header)
        self.assertIn('{ "Test gone", nullptr, 0, AnchorMatchMode::Unported, 0x00000000u, true }', header)

    def test_profile_set_must_match_catalog(self):
        catalog = with_overlay(base_catalog(), {})
        cases = {
            "missing overlay profile": [profile_for("1.0", BASE_STAMP, [CODE_ANCHOR])],
            "wrong stamp": [profile_for("1.0", BASE_STAMP, [CODE_ANCHOR]), profile_for("2.0", 0x1, [CODE_ANCHOR])],
        }
        for name, profiles in cases.items():
            with self.subTest(name), tempfile.TemporaryDirectory() as td:
                write_tree(Path(td), catalog, profiles)
                with self.assertRaises(ValueError):
                    gp.render(Path(td) / "profiles")


class PortToolTests(unittest.TestCase):
    def old_text(self) -> bytearray:
        text = bytearray(b"\x90" * 0x200)
        text[0x10:0x15] = b"\xAA\xBB\xCC\xDD\xEE"
        text[0x20:0x26] = b"\xA1\x00\x20\x40\x00\xC3"
        text[0x80:0x85] = b"\x11\x22\x33\x44\x55"
        return text

    def run_port(self, new_text: bytes, write: bool, label: str = "2.0") -> tuple[int, str, Path]:
        td = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, td, True)
        root = Path(td)
        write_tree(root, base_catalog(), [profile_for("1.0", BASE_STAMP, [CODE_ANCHOR, GONE_ANCHOR])])
        (root / "old.exe").write_bytes(exe_bytes(bytes(self.old_text()), BASE_STAMP))
        (root / "new.exe").write_bytes(exe_bytes(new_text, NEW_STAMP))
        argv = [str(root / "old.exe"), str(root / "new.exe"), "--label", label,
                "--catalog", str(root / "exu.json"), "--profiles", str(root / "profiles")]
        if write:
            argv.append("--write")
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = port.main(argv)
        return code, out.getvalue() + err.getvalue(), root

    def test_port_carries_unique_matches_only(self):
        new = bytearray(b"\x90" * 0x200)
        new[0x40:0x45] = b"\xAA\xBB\xCC\xDD\xEE"          # code moved 0x00401010 -> 0x00401040
        new[0x60:0x66] = b"\xA1\x00\x30\x40\x00\xC3"      # global moved 0x00402000 -> 0x00403000
        new[0x80:0x85] = b"\x11\x22\x33\x44\x55"          # Gone becomes ambiguous
        new[0x100:0x105] = b"\x11\x22\x33\x44\x55"
        code, output, root = self.run_port(bytes(new), write=True)
        self.assertEqual(code, 0, output)

        catalog = json.loads((root / "exu.json").read_text(encoding="utf-8"))
        entries = catalog["build_overlays"][0]["entries"]
        self.assertEqual(entries["Test/Code"], {"address": "0x00401040", "pattern": "AA BB CC DD EE"})
        self.assertEqual(entries["Test/Ref"], {"address": "0x00403000", "pattern": "A1 00 30 40 00 C3"})
        self.assertIsNone(entries["Test/Gone"])  # ambiguous in the new executable
        self.assertIsNone(entries["Test/Data"])  # address-only: nothing to verify
        self.assertEqual(catalog["build_overlays"][0]["build"],
                         {"label": "2.0", "time_date_stamps": [f"0x{NEW_STAMP:08X}"]})

        profile = json.loads((root / "profiles" / "bzr_2.0.json").read_text(encoding="utf-8"))
        anchors = {anchor["name"]: anchor for anchor in profile["anchors"]}
        self.assertEqual(anchors["Test code"]["expected_va"], "0x00401040")
        self.assertEqual(anchors["Test gone"]["source"], "unported")
        self.assertEqual(profile["time_date_stamps"], [f"0x{NEW_STAMP:08X}"])

        # The written pair renders, and the overlay's table reads 0 for nulls.
        header = ge.render(root / "exu.json")
        self.assertIn("0x00000000u, // Test::Gone", header.split("k1_2_0_Table")[1])
        self.assertIn("AnchorMatchMode::Unported", gp.render(root / "profiles"))

    def test_identity_port_reproduces_base(self):
        code, output, root = self.run_port(bytes(self.old_text()), write=False)
        self.assertEqual(code, 0, output)
        self.assertIn("Entries carried: 3 of 4 (0 relocated, 0 via OpenShim)", output)
        self.assertIn("Test/Data: no signature", output)
        self.assertIn("build 2.0 is unsupported: 1 engine address(es) missing: Test::Data", output)

    def test_unknown_old_build_is_refused(self):
        td = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, td, True)
        root = Path(td)
        write_tree(root, base_catalog(), [profile_for("1.0", BASE_STAMP, [CODE_ANCHOR])])
        (root / "old.exe").write_bytes(exe_bytes(bytes(self.old_text()), 0x1234))
        err = io.StringIO()
        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(err):
            code = port.main([str(root / "old.exe"), str(root / "old.exe"), "--label", "x",
                              "--catalog", str(root / "exu.json"), "--profiles", str(root / "profiles")])
        self.assertEqual(code, 2)
        self.assertIn("names no build", err.getvalue())


if __name__ == "__main__":
    unittest.main()
