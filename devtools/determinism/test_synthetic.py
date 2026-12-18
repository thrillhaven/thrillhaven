#!/usr/bin/env python3
"""Run the synthetic comparator through its command-line entry points."""

import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


SCRIPT = Path(__file__).with_name("synthetic.py")


class SyntheticTest(unittest.TestCase):
    def run_tool(self, *args, expected=0):
        result = subprocess.run([sys.executable, "-I", str(SCRIPT), *map(str, args)],
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, expected, result.stdout + result.stderr)
        return result.stdout.strip()

    def run_fixture(self, folder, name, step, *args):
        trace = folder / (name + ".json")
        save = folder / (name + ".save")
        self.run_tool("stub", trace, save, "--pass-step-us", step, *args)
        return trace, save

    def test_repeatability(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            for step in (33_000, 16_500, 8_250):
                a, save_a = self.run_fixture(folder, "a", step)
                b, save_b = self.run_fixture(folder, "b", step)
                self.assertEqual(a.read_bytes(), b.read_bytes())
                self.run_tool("compare-traces", a, b)
                self.run_tool("compare-saves", save_a, save_b)
                print(f"{step} us: independent runs match (1200 ticks and save bytes)")

    def test_mutations(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            a, _ = self.run_fixture(folder, "base", 33_000)
            controls = {
                "threshold": "tick 1 field tick_time_us: 31000 vs 31001",
                "rng": "tick 110 field rng:",
                "input": "tick 120 field input_consumed: 'buy' vs None",
            }
            baseline = json.loads(a.read_bytes())
            for mutation, prefix in controls.items():
                b, _ = self.run_fixture(folder, mutation, 33_000, "--mutation", mutation)
                actual = self.run_tool("compare-traces", a, b, expected=1)
                self.assertTrue(actual.startswith(prefix), actual)
                print(actual)
                changed = json.loads(b.read_bytes())
                if mutation == "threshold":
                    first = next((old, new) for old, new in zip(baseline, changed)
                                 if old["pass"] != new["pass"])
                    old, new = first
                    self.assertEqual(new["pass"], old["pass"] + 1)
                    print(f"threshold first pass shift at tick {old['tick']}: "
                          f"{old['pass']} vs {new['pass']}")
                if mutation == "input":
                    for trace, tick in ((baseline, 120), (changed, 121)):
                        consumed = [row["tick"] for row in trace if row["state"]["input_consumed"]]
                        self.assertEqual(consumed, [tick])

    def test_save_byte_changes(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            a = folder / "a.save"
            b = folder / "b.save"
            a.write_bytes(b"abc")
            for payload, offset in ((b"aBc", 1), (b"abc\x00", 3), (b"ab", 2)):
                b.write_bytes(payload)
                result = self.run_tool("compare-saves", a, b, expected=1)
                self.assertTrue(result.startswith(f"save first differing byte at offset {offset}"), result)
                print(result)


if __name__ == "__main__":
    unittest.main(verbosity=2)
