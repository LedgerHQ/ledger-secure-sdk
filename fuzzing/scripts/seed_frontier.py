#!/usr/bin/env python3
"""Plan directed KLEE seeds at the branch sides a corpus never takes.

A frontier side is a branch side that no corpus input takes while some input
takes the other side of the same condition: the fuzzer reaches the condition
but never flips it. Each corpus input is replayed once through the coverage
binary to learn which frontier conditions it evaluates. Sides that exactly the
same inputs evaluate form one target (a function's checks usually do), so a
function with ten unflipped checks does not get ten times the seeds.

Targets are served rarest first (fewest inputs evaluating them), round-robin,
one input each per round. For each pick, replays of the session cut after step
0, 1, ... find the first step r at which the input evaluates the target's
condition. Only steps 0..r can change it, so the pick plans the windows of
those steps (input_to_ktest.py --windows), one seed each; windows another pick
already planned are not counted twice. A pick whose windows would take the plan
past --max seeds is dropped, and planning stops at --max or after a round in
which no pick added a window:

  [prefix][env][header][step 0][step 1][step r][step r+1]...[padding]
                        w0      w1      wr      not planned: they run after it

One seed per step rather than one seed with all of them symbolic: the value
that decides a branch is often set steps before the one that tests it (a
network byte in the metadata step, tested when signing), and a seed with every
step's values symbolic forks on all of them before it gets there.

With --taint-binary (taint_build.py), a pick first asks taint_probe.py which
bytes of the input the comparisons on its target's lines depend on, among the
prefix, env, header and every step's window (tags and lengths stay concrete,
as in a window). If some do, the pick is one seed with exactly those bytes
symbolic: KLEE forks where the target tests them and nowhere else, and the
seed costs one of the --max instead of one per step. A line that only tests
what a call returns takes the bytes the callees compare instead ("via":
"callees"). A target none of those bytes reaches asks again with the length
prefixes and TLV lengths a values window leaves out too: a symbolic length
makes every parser that reads it fork, so it only gets a seed when nothing
else flips the target, and when its comparisons read at most 2 lengths (more
is the parser's running offset, the sum of every length before it). A length
is one number, so the seed has all of its bytes symbolic when a comparison
reads any of them: on the seed, `p[0] == 0xAB && p[1] == 0xCD` over a 2-byte
length prefix only runs its first test. A target no byte flows into at all (a
side decided by state, not by input) gets the step windows above, and so does
one that depends on more than --taint-max bytes: through a hash, an allocator
or a list walk, every byte before it does, and KLEE cannot use that. Each
round plans all its taint seeds before any windows, so the targets that take
r+1 seeds do not crowd out those taking one:

  op[0] == '\\0' at gtp_tx_info.c:206    pick bytes [287]          1 seed
  if (!is_zeroes_buffer(delegate, 20))  pick the bytes it tests   1 seed
  tx_info == NULL at gcs_value.c:218    windows of steps 0..r     r+1 seeds

  seed_frontier.py --manifest M [--fuzzer T] --app-dir DIR --binary COV_BIN
                   --prefix-size P --input-size N [--windows MODE] [--max N]
                   [--taint-binary TAINT_BIN [--taint-max N]] [--shuffle-seed S]
                   [--jobs J]
                   PLAN_JSON CORPUS_DIR

COV_BIN is the target's coverage-instrumented fuzzer; LLVM_PROFDATA, LLVM_COV
and LLVM_SYMBOLIZER name the matching llvm-profdata, llvm-cov and
llvm-symbolizer (default: unversioned). Only the app's own files count: under
DIR once symlinks are resolved, and outside the manifest's coverage
exclude_regexes. They are named relative to DIR; the SDK, wherever it is
checked out, never gives a target. MODE (default: values) is the --windows
mode the seeds will use; a window it leaves empty is not planned. PLAN_JSON
lists the picks, each with the windows it adds (or the bytes, from taint) and
the sides it aims at; input_to_ktest.py --plan writes those seeds first:

  {"inputs": 1220, "frontier_sides": 217, "targets": 63, "seeds": 64, "picks": [
     {"input": ".../corpus/ab12...", "reach_step": 3, "windows": [0, 1, 2, 3],
      "inputs_reaching": 16, "sides": ["src/action.c:358 false", ...]},
     {"input": ".../corpus/cd34...", "bytes": [287], "windows": [], ...}, ...]}
"""

import argparse
import collections
import concurrent.futures as cf
import json
import os
import random
import re
import subprocess
import sys
import tempfile

from fuzz_manifest import FUZZ_ENV_LEN, get_target, read_manifest
from input_to_ktest import (
    WINDOW_MODES,
    _step_length_fields,
    _step_offsets,
    seed_bytes,
    window_offsets,
)
from taint_probe import Taint

REPLAY_TIMEOUT_SEC = 25
# A comparison reading more lengths reads the TLV parser's running offset.
LENGTHS_MAX = 2


class Coverage:
    """Branch conditions one replay of the coverage binary evaluates."""

    def __init__(self, binary, excludes, root):
        self.binary = binary
        self.excludes = [re.compile(r) for r in excludes]
        self.root = root
        self.profdata = os.environ.get("LLVM_PROFDATA", "llvm-profdata")
        self.cov = os.environ.get("LLVM_COV", "llvm-cov")
        self._names = {}

    def app_file(self, path):
        """`path` relative to the app dir, or None when it is outside the app or excluded."""
        if path not in self._names:
            rel = os.path.relpath(os.path.realpath(path), self.root)
            outside = rel == os.pardir or rel.startswith(os.pardir + os.sep)
            self._names[path] = (None if outside or any(r.search(path) for r in self.excludes)
                                 else rel)
        return self._names[path]

    def conditions(self, data):
        """{(file, line, block, condition): (true count, false count)} of the conditions `data` evaluates.

        llvm-cov numbers the two sides of a line's n-th condition 2n and 2n + 1.
        """
        with tempfile.TemporaryDirectory() as tmp:
            inp, raw, prof = (os.path.join(tmp, n) for n in ("input", "p.profraw", "p.profdata"))
            with open(inp, "wb") as fh:
                fh.write(data)
            try:
                subprocess.run([self.binary, f"-timeout={REPLAY_TIMEOUT_SEC}", inp],
                               env=dict(os.environ, LLVM_PROFILE_FILE=raw),
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                               timeout=REPLAY_TIMEOUT_SEC + 10, check=False)
            except subprocess.TimeoutExpired:
                return {}
            if not os.path.exists(raw):
                return {}  # crashed before writing its profile
            subprocess.run([self.profdata, "merge", "-sparse", raw, "-o", prof], check=True)
            lcov = subprocess.run([self.cov, "export", "-format=lcov", "-skip-functions",
                                   self.binary, "-instr-profile=" + prof],
                                  capture_output=True, text=True, check=True).stdout
        out, name = {}, None
        for row in lcov.splitlines():
            if row.startswith("SF:"):
                name = self.app_file(row[3:])
            elif name and row.startswith("BRDA:"):
                line, block, branch, taken = row[5:].split(",")
                if taken == "-":
                    continue
                key = (name, int(line), int(block), int(branch) // 2)
                counts = out.setdefault(key, [0, 0])
                counts[int(branch) % 2] += int(taken)
        return {k: tuple(v) for k, v in out.items() if sum(v) > 0}


def _inputs(corpus):
    return sorted(os.path.join(corpus, n) for n in os.listdir(corpus)
                  if not n.startswith(".") and os.path.isfile(os.path.join(corpus, n)))


def side_name(cond, side):
    nth = f" #{cond[3] + 1}" if cond[3] else ""
    return f"{cond[0]}:{cond[1]}{nth} {'true' if side == 0 else 'false'}"


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--manifest", required=True)
    ap.add_argument("--fuzzer", help="target name; required for a multi-target manifest")
    ap.add_argument("--app-dir", required=True, help="side names are relative to it")
    ap.add_argument("--binary", required=True, help="the target's coverage binary")
    ap.add_argument("--prefix-size", type=int, required=True)
    ap.add_argument("--input-size", type=int, required=True)
    ap.add_argument("--windows", choices=WINDOW_MODES, default="values",
                    help="the input_to_ktest.py --windows mode of the seeds (default: values)")
    ap.add_argument("--max", type=int, default=64, help="seeds (windows) to plan (default: 64)")
    ap.add_argument("--taint-binary", help="taint_build.py binary: aim each pick at the bytes its target depends on")
    ap.add_argument("--taint-max", type=int, default=64,
                    help="a target depending on more bytes gets windows instead (default: 64; 0: no limit)")
    ap.add_argument("--shuffle-seed", type=int, default=0, help="orders inputs within a target")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    ap.add_argument("plan")
    ap.add_argument("corpus")
    args = ap.parse_args()

    manifest = read_manifest(args.manifest)
    if not get_target(manifest, args.fuzzer)["target"].get("sequence"):
        ap.error("directed seeds need a sequence target")
    cov = Coverage(args.binary, manifest["coverage"]["exclude_regexes"], os.path.realpath(args.app_dir))
    head_len = FUZZ_ENV_LEN + manifest["harness"]["header_len"]

    # The session each seed would replay: the steps input_to_ktest.py keeps.
    sessions, objects = {}, {}
    for path in _inputs(args.corpus):
        with open(path, "rb") as fh:
            data = fh.read()
        seed = seed_bytes(data, manifest, True, args.prefix_size, args.input_size)
        if seed is not None:
            sessions[path] = (seed[0][:args.prefix_size + head_len], seed[1])
            objects[path] = seed[0]
    taint = (Taint(os.path.realpath(args.taint_binary), os.path.realpath(args.app_dir))
             if args.taint_binary else None)

    def taint_bytes(path, conds):
        """(offsets of the seed object of `path` the comparisons on the lines of `conds` depend on,
        or failing those the comparisons in the functions they call; whether callees gave them)."""
        if taint is None:
            return [], False
        steps = sessions[path][1]
        cands = set(range(args.prefix_size + head_len))
        for offsets in _step_offsets(manifest, steps, args.prefix_size, args.windows):
            cands.update(offsets)
        lengths = [f for f in _step_length_fields(manifest, steps, args.prefix_size)
                   if not cands.issuperset(f)]
        lines = {(c[0], c[1]) for c in conds}
        for extra in ([], lengths) if lengths else ([],):
            for callees in (False, True):
                deps = taint.depends(objects[path], cands.union(*extra), lines, callees=callees)
                read = [f for f in extra if not set(f).isdisjoint(deps)]
                if len(read) > LENGTHS_MAX:
                    continue
                deps = sorted(set(deps).union(*read))
                if deps and (not args.taint_max or len(deps) <= args.taint_max):
                    return deps, callees
        return [], False

    def cut(path, k):
        """The session of `path` up to and including step k."""
        head, steps = sessions[path]
        return head + b"".join(steps[:k + 1])

    ex = cf.ThreadPoolExecutor(args.jobs)
    evaluated = dict(zip(sessions, ex.map(lambda p: cov.conditions(cut(p, len(sessions[p][1]))),
                                          sessions)))

    totals = collections.defaultdict(lambda: [0, 0])
    for conds in evaluated.values():
        for cond, counts in conds.items():
            totals[cond][0] += counts[0]
            totals[cond][1] += counts[1]
    frontier = {cond: (0 if t == 0 else 1) for cond, (t, f) in totals.items() if (t == 0) != (f == 0)}
    reaching = collections.defaultdict(list)
    for path, conds in evaluated.items():
        for cond in conds.keys() & frontier.keys():
            reaching[cond].append(path)
    groups = collections.defaultdict(list)
    for cond, paths in reaching.items():
        groups[tuple(sorted(paths))].append(cond)
    rng = random.Random(args.shuffle_seed)
    targets = []
    for paths, conds in sorted(groups.items(), key=lambda g: (len(g[0]), sorted(g[1]))):
        order = list(paths)
        rng.shuffle(order)
        targets.append({"conds": sorted(conds), "inputs": order, "next": 0})

    prefixes = {}  # path -> [conditions the session cut after step k evaluates, for each k]

    def reach_step(path, conds):
        if path not in prefixes:
            ks = range(len(sessions[path][1]))
            prefixes[path] = list(ex.map(lambda k: cov.conditions(cut(path, k)).keys(), ks))
        return next((k for k, seen in enumerate(prefixes[path]) if any(c in seen for c in conds)),
                    None)

    planned = set()  # (path, step) of every window planned so far, (path, bytes) of every taint seed
    picks = []

    def pick(t, path, **how):
        picks.append({"input": path, **how, "inputs_reaching": len(t["inputs"]),
                      "sides": [side_name(c, frontier[c]) for c in t["conds"]]})

    placed = True
    while placed and len(planned) < args.max:
        placed = False
        turn = []
        for t in targets:
            if t["next"] < len(t["inputs"]):
                turn.append((t, t["inputs"][t["next"]]))
                t["next"] += 1
        # Every target's one-seed taint pick first, then the window picks with what they leave.
        untainted = []
        for at in range(0, len(turn), args.jobs):
            if len(planned) >= args.max:
                break
            chunk = turn[at:at + args.jobs]
            for (t, path), (deps, callees) in zip(
                    chunk, ex.map(lambda tp: taint_bytes(tp[1], tp[0]["conds"]), chunk)):
                if not deps:
                    untainted.append((t, path))
                elif (path, tuple(deps)) not in planned and len(planned) < args.max:
                    planned.add((path, tuple(deps)))
                    placed = True
                    pick(t, path, bytes=deps, windows=[], **({"via": "callees"} if callees else {}))
        for t, path in untainted:
            if len(planned) >= args.max:
                break
            r = reach_step(path, t["conds"])
            if r is None:
                continue
            steps = sessions[path][1]
            new = [i for i in range(r + 1) if (path, i) not in planned
                   and window_offsets(manifest, steps[i], args.windows)]
            if not new or len(planned) + len(new) > args.max:
                continue
            planned.update((path, i) for i in new)
            placed = True
            pick(t, path, reach_step=r, windows=new)
    ex.shutdown()

    plan = {"inputs": len(sessions), "frontier_sides": len(frontier), "targets": len(targets),
            "seeds": len(planned), "picks": picks}
    with open(args.plan, "w", encoding="utf-8") as fh:
        json.dump(plan, fh, indent=1)
        fh.write("\n")
    aimed = sum(1 for p in picks if p.get("bytes"))
    via = sum(1 for p in picks if p.get("via"))
    note = (f", {aimed} of the picks aimed by taint, {via} of them by callees"
            f" ({taint.replays} replays)" if taint else "")
    print(f"{len(planned)} directed seed(s) planned in {args.plan} for {len(picks)} pick(s): "
          f"{len(frontier)} frontier side(s) in {len(targets)} target(s), "
          f"from {len(sessions)} input(s){note}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
