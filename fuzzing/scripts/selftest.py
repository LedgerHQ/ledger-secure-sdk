#!/usr/bin/env python3
"""Seed self-test of one harness target; ledger_harness_add_app() registers it with CTest.

    selftest.py <fuzzer> <seeds dir> [--must-reach FUNC ...] [--canary HOSTMEM]
                [--enum-model ZON --overrides FILE]

Checks on the generated corpus:
  * every cmd_<name> seed reaches the app's command handler: no step is left
    unparsed or answered INS/CLA not supported (6D00/6E00), which would mean
    the manifest's command table disagrees with the app's dispatcher;
  * every must_reach function of the manifest target is covered by the corpus.

With --canary, also runs the <target>_hostmem binary once with
FUZZ_SELFTEST_CANARY set: its deliberate one-byte APP_MEM overflow must abort
under ASan. A clean exit means the host-malloc allocator wrapping regressed and
real APP_MEM overflows would go unreported (V-689).

With --enum-model/--overrides, checks that every `= enum <T>` override in the
overrides file expanded in the build's generated model: Absolution derives the
value set from the app's own enum, so a hand-written list can no longer drift
behind the source enum (V-684, V-701). A `= enum` line whose field is missing
from the model, or did not become a 2+ value domain, fails.
"""

import argparse
import os
import re
import subprocess
import sys

REJECTED = ("sw=6d00", "sw=6e00", "sw=unparsed")
COVERED = re.compile(r"COVERED_FUNC: hits: \d+ edges: \d+/\d+ (\S+)")


def run(fuzzer, args, **env):
    env = dict(os.environ, LLVM_PROFILE_FILE=os.devnull, **env)
    res = subprocess.run([fuzzer, *args], env=env, capture_output=True, text=True, check=False)
    if res.returncode != 0:
        sys.stderr.write(res.stderr[-4000:])
        raise SystemExit(f"error: {os.path.basename(fuzzer)} exited {res.returncode}")
    return res.stdout + res.stderr


def rejected_steps(fuzzer, seeds):
    files = sorted(os.path.join(seeds, f) for f in os.listdir(seeds) if f.startswith("cmd_"))
    if not files:
        return []
    errors, seed = [], None
    # Given files rather than a directory, libFuzzer prints "Running: <file>" per input.
    for line in run(fuzzer, files, FUZZ_TRACE="1").splitlines():
        if line.startswith("Running: "):
            seed = os.path.basename(line[len("Running: "):])
        elif line.startswith("[fuzz] step=") and any(r in line for r in REJECTED):
            errors.append(f"{seed}: {line}")
    return errors


def unreached(fuzzer, seeds, must_reach):
    if not must_reach:
        return []
    covered = set(COVERED.findall(run(fuzzer, ["-runs=0", "-print_coverage=1", seeds])))
    return [f for f in must_reach if f not in covered]


def canary_fires(hostmem, seeds):
    """True when the hostmem binary aborts on the deliberate APP_MEM overflow."""
    files = sorted(os.path.join(seeds, f) for f in os.listdir(seeds))
    env = dict(os.environ, FUZZ_SELFTEST_CANARY="1", LLVM_PROFILE_FILE=os.devnull)
    # -runs=0 still runs each input once; one triggers the overflow in entry.
    res = subprocess.run([hostmem, "-runs=0", *files], env=env,
                         capture_output=True, text=True, check=False)
    out = res.stdout + res.stderr
    # ASan aborts non-zero; require its overflow report so a crash for any other
    # reason does not pass as the canary.
    return res.returncode != 0 and "overflow" in out.lower()


def enum_overrides(overrides_path):
    """(global, field) selectors of each `g.field = enum <T>` line."""
    out = []
    with open(overrides_path, encoding="utf-8") as fh:
        for line in fh:
            line = line.split("#", 1)[0].strip()
            if "=" not in line:
                continue
            selector, rhs = (p.strip() for p in line.split("=", 1))
            if rhs.split()[:1] != ["enum"] or "." not in selector:
                continue
            g, f = selector.split(".", 1)
            out.append((g, "." + f))
    return out


def model_value_counts(zon_path):
    """{(global, field): value_count} for every `values` domain in the model.

    The model groups fields under a global and spells a domain as
    `.domain = .{ .values = .{ "..", ".." } }`, inline or across lines.
    """
    counts, g, f, in_values = {}, None, None, False
    with open(zon_path, encoding="utf-8") as fh:
        for raw in fh:
            s = raw.strip()
            name = re.match(r'\.name = "([^"]*)"', s)
            if name:
                n = name.group(1)
                f = n if n.startswith(".") else None
                if not n.startswith("."):
                    g = n
                in_values = False
                continue
            if not in_values and ".values = .{" in s and g and f:
                counts[(g, f)] = 0
                in_values = True
                s = s.split(".values = .{", 1)[1]  # count any inline values too
            if in_values:
                counts[(g, f)] += s.count('"') // 2
                if "}" in s:
                    in_values = False
    return counts


def enum_drift(zon_path, overrides_path):
    counts = model_value_counts(zon_path)
    bad = []
    for g, f in enum_overrides(overrides_path):
        n = counts.get((g, f))
        if n is None:
            bad.append(f"{g}{f}: `= enum` override matched no `values` field in the model")
        elif n < 2:
            bad.append(f"{g}{f}: enum expanded to {n} value(s), expected 2+")
    return bad


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("fuzzer")
    ap.add_argument("seeds")
    ap.add_argument("--must-reach", nargs="*", default=[])
    ap.add_argument("--canary", help="<target>_hostmem binary for the APP_MEM overflow check")
    ap.add_argument("--enum-model", help="generated fuzzer.c.zon model")
    ap.add_argument("--overrides", help="domain-overrides.txt with `= enum <T>` lines")
    args = ap.parse_args()

    failed = False
    for e in rejected_steps(args.fuzzer, args.seeds):
        print(f"rejected by the dispatcher: {e}")
        failed = True
    for f in unreached(args.fuzzer, args.seeds, args.must_reach):
        print(f"must_reach not covered by the seeds: {f}")
        failed = True
    if args.canary and not canary_fires(args.canary, args.seeds):
        print(f"APP_MEM canary did not fire in {os.path.basename(args.canary)}")
        failed = True
    if args.enum_model and args.overrides:
        for e in enum_drift(args.enum_model, args.overrides):
            print(f"enum override drifted from the model: {e}")
            failed = True
    if failed:
        return 1
    extra = ""
    if args.canary:
        extra += ", APP_MEM canary fires"
    if args.enum_model and args.overrides:
        extra += ", enum overrides match the model"
    print(f"ok: {os.path.basename(args.fuzzer)} seeds dispatch, "
          f"{len(args.must_reach)} must_reach covered{extra}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
