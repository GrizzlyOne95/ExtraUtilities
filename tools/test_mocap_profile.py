#!/usr/bin/env python3
"""Host checks for tools/mocap_profile.py on hand-made [MOCAP] logs."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from mocap_profile import parse, profile, to_lua


def sample(t, tr=120.0, vf=0.0, vr=10.0, keys="W"):
    return f"[MOCAP] s t={t:.3f} tr={tr:.3f} vf={vf:.3f} vr={vr:.3f} keys={keys} tlos=true;"


def log():
    """Two seconds a leg, 30 s of samples, a lead of 1.5 with one wild shot."""
    out = ["[MOCAP] begin session=t version=0.1 rate=10;"]
    for i in range(300):
        t = i / 10
        leg = int(t // 2)
        tr = 90.0 if t < 10 else (150.0 if t < 20 else 210.0)
        out.append(sample(t, tr=tr, vf=6.0 if tr > 150 else (-4.0 if tr < 100 else 0.0),
                          vr=10.0 if leg % 2 == 0 else -10.0))
        if i % 5 == 0:
            mask = 1 if tr < 150 else 2
            out.append(f"[MOCAP] shot t={t:.3f} wm={mask} ammo=1 tr={tr:.3f} off=0.150 "
                       f"k=1.500 kres=0;" if i != 100 else
                       f"[MOCAP] shot t={t:.3f} wm={mask} ammo=1 tr={tr:.3f} off=0.400 k=-1 kres=0.300;")
        if i % 20 == 19:
            out.append(f"[MOCAP] reverse t={t:.3f} dir=1 leg=2.000 tr={tr:.3f};")
    out.append("[MOCAP] hurt t=3.900 dmg=20;")
    out.append("[MOCAP] hit t=5.000 dmg=10;")
    out.append("[MOCAP] jump t=12.000 blocked=true;")
    out.append("[MOCAP] land t=12.700 air=0.700;")
    out.append("[MOCAP] end t=30;")
    # BZLogger.txt: timestamps in front and no line breaks after prints.
    return "".join(f"2026-12-11 15:00:00 {line}" for line in out)


class ProfileTests(unittest.TestCase):
    def setUp(self):
        self.prof = profile(parse(log()))

    def test_parse_without_line_breaks(self):
        records = parse(log())
        self.assertEqual(records[0][0], "begin")
        self.assertEqual(sum(1 for kind, _ in records if kind == "s"), 300)

    def test_range_and_movement(self):
        p = self.prof
        self.assertAlmostEqual(p["range"]["preferred"], 150.0, delta=1)
        self.assertLess(p["range"]["near"], p["range"]["far"])
        self.assertGreater(p["closeIn"], 0)
        self.assertLess(p["backOff"], 0)
        self.assertGreater(p["strafeShare"], 0.9)
        self.assertTrue(all(abs(v - 2.0) < 1e-6 for v in p["legs"]))

    def test_lead_ignores_shots_that_fit_no_lead(self):
        self.assertEqual(self.prof["leadPattern"], [1.5, 1.5])

    def test_zero_residual_counts(self):
        # kres=0 is a perfect fit, not a missing value.
        self.assertIsNotNone(self.prof["leadMedian"])
        self.assertLess(self.prof["fireAngle"], 0.05)

    def test_events(self):
        p = self.prof
        self.assertEqual(p["reverseOnHurt"], 1.0)
        self.assertEqual(p["jumpBlockedShare"], 1.0)
        self.assertAlmostEqual(p["jumpAir"], 0.7, delta=1e-6)
        self.assertEqual(p["shots"], 60)
        self.assertEqual(p["hits"], 1)

    def test_weapons_by_range(self):
        masks = {b["mask"] for b in self.prof["weapons"]}
        self.assertEqual(masks, {1, 2})

    def test_lua_output_loads(self):
        text = to_lua(self.prof)
        self.assertTrue(text.lstrip().startswith("--"))
        self.assertIn("return {", text)
        for lua in ("lua5.1", "lua5.4", "lua", "luajit"):
            try:
                done = subprocess.run([lua, "-e", "local p = assert(loadstring or load)(io.read('*a'))() "
                                       "assert(p.version == 1 and p.range.preferred > 0)"],
                                      input=text, text=True, capture_output=True)
            except FileNotFoundError:
                continue
            self.assertEqual(done.returncode, 0, done.stderr)
            break

    def test_empty_log(self):
        p = profile(parse("nothing recorded"))
        self.assertEqual(p["shots"], 0)
        self.assertEqual(p["leadPattern"], [])

    def test_command_line(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "BZLogger.txt"
            src.write_text(log())
            out = Path(tmp) / "profile.lua"
            tool = Path(__file__).with_name("mocap_profile.py")
            subprocess.run([sys.executable, str(tool), str(src), "-o", str(out)], check=True)
            self.assertIn("leadPattern", out.read_text())


if __name__ == "__main__":
    unittest.main()
