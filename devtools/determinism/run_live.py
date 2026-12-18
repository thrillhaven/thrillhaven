#!/usr/bin/env python3
"""Live no-input determinism gate (spike W3a). Test only, never part of a player's build.

Runs the game from a private data profile on TPW_FIXED_CLOCK=<step> microseconds a pass, with the test-only state digest
(CMake option TPW_TEST_STATE_DIGEST, env TPW_TEST_DIGEST_OUT), through the lobby recipe up to the first park's gate and then NO
input. The lobby clicks are scaled so they land at the same fixed-clock time in every arm (pass number x 33000/step). Each tick the
game writes a digest line; a run is compared with another by tick, field by field, the context after " | " (pass, sampled clock)
left out because it legitimately differs between arms.

  run_live.py run   --binary B --label L --step 33000 --ticks 3000 [--full-every 100] [--control NAME]
  run_live.py compare A.txt B.txt [--max-tick N]

Runs and captures stay under the data side (/Users/jason/dev/tpw-gamedata/_private-runs/W3a/); only this script and its text
output are for the repository and the evidence folder. Display: a user-activity assertion (caffeinate -u -d) only.
"""
import argparse
import math
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

DATA_ROOT = Path("/Users/jason/dev/tpw-gamedata")
RUNS = Path(os.environ.get("TPW_DETERMINISM_RUNS", str(DATA_ROOT / "_private-runs/W3a/runs")))   # a private folder per session
BASE_STEP = 33000
LOBBY_CLICKS = [(1326, 121, 200), (1418, 566, 300), (143, 1177, 800)]   # x, y, pass at the base step (devtools/playtest.sh recipe)
TYPE_NAME = ("Tess", 230)
PARK_PASSES_AT_BASE = 1800   # generous allowance for the load and the park's first passes at the base step


def run_game(binary, label, step, ticks, full_every, extra_env, ini_extra=""):
    scale = BASE_STEP // step
    assert BASE_STEP % step == 0
    out = RUNS / label
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    data = out / "data"
    data.mkdir()
    profile = DATA_ROOT / "profile"
    for name in ("assets", "packs", "saves", "icon.png"):
        (data / name).symlink_to(profile / name)
    (data / "launcher.ini").write_text((profile / "launcher.ini").read_text() + ini_extra)
    frames = scale * PARK_PASSES_AT_BASE + math.ceil((ticks + 200) * 31000 / step)
    recipe = []
    for x, y, p in LOBBY_CLICKS:
        recipe += ["--click", f"{x},{y}@{p * scale}"]
    recipe += ["--type", f"{TYPE_NAME[0]}@{TYPE_NAME[1] * scale}"]
    cmd = [str(binary), "--data", str(data), "--user", str(out / "user"), "--play", "us-pc", "--windowed", "--background", "--mute",
           "--no-movies", "--no-preload", "--aspect", "4:3", "--resolution", "2048x1536", "--frames", str(frames), *recipe]
    env = dict(os.environ)
    for key in ("TPW_VSYNC_EVERY_REFRESH", "TPW_RATE_LOG"):
        env.pop(key, None)
    env["TPW_FIXED_CLOCK"] = str(step)
    env["TPW_TEST_DIGEST_OUT"] = str(out / "digest.txt")
    env["TPW_TEST_DIGEST_FULL_EVERY"] = str(full_every)
    env.update(extra_env)
    started = time.monotonic()
    awake = subprocess.Popen(["/usr/bin/caffeinate", "-u", "-d", "-t", "1800"])
    try:
        with (out / "run.log").open("w") as log:
            rc = subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, env=env, timeout=1500).returncode
    finally:
        awake.terminate()
    lines = (out / "digest.txt").read_text().count("\n") if (out / "digest.txt").exists() else 0
    print(f"{label}: rc={rc} step={step} frames={frames} digest_lines={lines} elapsed={time.monotonic() - started:.0f}s")
    return out / "digest.txt"


def parse(path):
    records = {}
    for line in Path(path).read_text().splitlines():
        head, _, context = line.partition(" | ")
        fields = dict(part.split("=", 1) for part in head.split())
        records[int(fields["tick"])] = (fields, context)
    return records


def compare(path_a, path_b, max_tick=None, quiet=False):
    """Returns (equal, ticks_compared, message). Fields compared: everything before ' | '. The first difference is named."""
    a, b = parse(path_a), parse(path_b)
    common = sorted(set(a) & set(b))
    if max_tick is not None:
        common = [t for t in common if t <= max_tick]
    if not common:
        return False, 0, "no common ticks"
    for tick in common:
        fa, ca = a[tick]
        fb, cb = b[tick]
        for name in fa:
            if fa.get(name) != fb.get(name):
                return False, len(common), f"first difference at tick {tick}, field {name}: {fa.get(name)} vs {fb.get(name)} (context A: {ca}; B: {cb})"
        extra = set(fb) - set(fa)
        if extra:
            return False, len(common), f"first difference at tick {tick}, extra fields {sorted(extra)}"
    return True, len(common), f"equal over {len(common)} ticks (tick {common[0]} to {common[-1]})"


def main():
    parser = argparse.ArgumentParser()
    sub = parser.add_subparsers(dest="mode", required=True)
    r = sub.add_parser("run")
    r.add_argument("--binary", required=True)
    r.add_argument("--label", required=True)
    r.add_argument("--step", type=int, required=True)
    r.add_argument("--ticks", type=int, default=3000)
    r.add_argument("--full-every", type=int, default=100)
    r.add_argument("--env", action="append", default=[], help="KEY=VALUE added to the game's environment")
    r.add_argument("--ini", action="append", default=[], help="KEY=VALUE appended to the run's launcher.ini (a key the profile has is overridden by the later line)")
    c = sub.add_parser("compare")
    c.add_argument("a")
    c.add_argument("b")
    c.add_argument("--max-tick", type=int)
    args = parser.parse_args()
    if args.mode == "run":
        extra = dict(item.split("=", 1) for item in args.env)
        ini_extra = "".join(f"\n{item}\n" for item in args.ini)
        run_game(args.binary, args.label, args.step, args.ticks, args.full_every, extra, ini_extra)
        return 0
    equal, count, message = compare(args.a, args.b, args.max_tick)
    print(("EQUAL: " if equal else "DIFFERENT: ") + message)
    return 0 if equal else 1


if __name__ == "__main__":
    sys.exit(main())
