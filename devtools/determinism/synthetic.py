#!/usr/bin/env python3
"""Exercise the W2 comparator without launching the game."""

import argparse
import hashlib
import json
import sys
from pathlib import Path


def canonical(value):
    return json.dumps(value, sort_keys=True, separators=(",", ":"), allow_nan=False).encode("ascii")


def simulate(pass_step_us, mutation):
    """Produce a complete synthetic tick trace and synthetic save bytes."""
    tick_step_us = 31_001 if mutation == "threshold" else 31_000
    scheduled_tick = 121 if mutation == "input" else 120
    tick_time_us = 0
    rng = 123
    cash = 1000
    turn = 0
    trace = []

    def draw():
        nonlocal rng
        rng = (1664525 * rng + 1013904223) % (1 << 32)
        return rng

    for outer_pass in range(1, 10_001):
        # Quantize the fixed pass clock to milliseconds before testing the boundary.
        clock_us = outer_pass * pass_step_us // 1000 * 1000
        while clock_us > tick_time_us:
            tick_time_us += tick_step_us
            tick = len(trace) + 1
            action = "buy" if tick == scheduled_tick else None
            if action:
                cash -= 20
            if mutation == "rng" and tick == 110:
                draw()
            if tick % 8 == 0:
                turn += 1
                cash += draw() % 11

            state = {
                "tick_time_us": tick_time_us,
                "input_consumed": action,
                "cash": cash,
                "rng": rng,
                "turn": turn,
            }
            trace.append({
                "tick": tick,
                "state": state,
                "sha256": hashlib.sha256(canonical(state)).hexdigest() if tick % 100 == 0 else None,
                "pass": outer_pass,
                "clock_us": clock_us,
            })
            if tick == 1200:
                return trace, canonical(state)
    raise RuntimeError("synthetic fixture did not reach tick 1200")


def compare_trace(left, right):
    for position, (a, b) in enumerate(zip(left, right), start=1):
        if a["tick"] != position or b["tick"] != position:
            return f"row {position}: invalid tick sequence ({a['tick']} vs {b['tick']})"
        # Compare fields before checking digests to retain semantic diagnostics.
        fields = dict.fromkeys(["input_consumed", *a["state"], *b["state"]])
        for field in fields:
            if ((field in a["state"]) != (field in b["state"])
                    or canonical(a["state"].get(field)) != canonical(b["state"].get(field))):
                return tick_difference(a, b, field, a["state"].get(field), b["state"].get(field))
        for field in ("sha256", "pass", "clock_us"):
            if a[field] != b[field]:
                return tick_difference(a, b, field, a[field], b[field])
    if len(left) != len(right):
        return f"tick {min(len(left), len(right)) + 1}: trace lengths {len(left)} vs {len(right)}"
    if not left:
        return "empty tick traces"
    return None


def tick_difference(a, b, field, left, right):
    return (f"tick {a['tick']} field {field}: {left!r} vs {right!r} "
            f"(pass {a['pass']} vs {b['pass']}, turn {a['state']['turn']} vs {b['state']['turn']})")


def compare_save(left, right):
    # Ordinary saves have an empty mask. Check the actual bytes, including a
    # trailing difference, without printing any save content.
    for offset, (a, b) in enumerate(zip(left, right)):
        if a != b:
            return f"save first differing byte at offset {offset}"
    if len(left) != len(right):
        return f"save first differing byte at offset {min(len(left), len(right))} (length mismatch)"
    if not left:
        return "empty saves"
    return None


def positive_int(value):
    result = int(value)
    if result <= 0:
        raise argparse.ArgumentTypeError("must be positive")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    stub = commands.add_parser("stub")
    stub.add_argument("trace", type=Path)
    stub.add_argument("save", type=Path)
    stub.add_argument("--pass-step-us", type=positive_int, required=True)
    stub.add_argument("--mutation", choices=("threshold", "rng", "input"))
    for command in ("compare-traces", "compare-saves"):
        comparison = commands.add_parser(command)
        comparison.add_argument("left", type=Path)
        comparison.add_argument("right", type=Path)
    args = parser.parse_args()
    try:
        if args.command == "stub":
            trace, save = simulate(args.pass_step_us, args.mutation)
            args.trace.write_bytes(canonical(trace))
            args.save.write_bytes(save)
            return 0
        if args.command == "compare-traces":
            difference = compare_trace(json.loads(args.left.read_bytes()), json.loads(args.right.read_bytes()))
        else:
            difference = compare_save(args.left.read_bytes(), args.right.read_bytes())
    except (OSError, ValueError, TypeError, KeyError, RuntimeError) as error:
        print(f"comparison or fixture failed: {type(error).__name__}", file=sys.stderr)
        return 2
    if difference:
        print(difference)
        return 1
    print("equal")
    return 0


if __name__ == "__main__":
    sys.exit(main())
