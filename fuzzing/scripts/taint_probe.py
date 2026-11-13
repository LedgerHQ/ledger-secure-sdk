#!/usr/bin/env python3
"""Input bytes the comparisons on a source line depend on, from a taint build.

taint_build.py builds a harness with DataFlowSanitizer. One replay, some input
bytes labelled, tells which labels reached the comparisons of each source line
(their operands, memcmp and strcmp results included). Only 8 labels exist, so
the bytes a line depends on are found by group testing: the candidates are cut
into at most 8 runs of consecutive bytes, one label each; the runs whose label
reaches the line are cut again, until single bytes:

  candidates  [........................................]   replay 1: 8 runs
              [.....][.....][.....][.....][.....][.....]
                            ^ reaches the line
              [.][.][.][.][.][.][.]                           replay 2: 8 runs
                       ^ byte 287

A line that depends on d of n candidate bytes takes about d * log8(n) replays,
a few milliseconds each. The dependence is data flow only: a byte that decides
whether the line runs at all, but not what it compares, is not found. Nor is
one a line tests through what a call returns, if (!is_zeroes_buffer(...)):
the callee's result follows its branches, not its operands. --callees asks
for the bytes the functions the line calls compare instead (3 calls deep).

  taint_probe.py --binary TAINT_BIN --app-dir DIR --line FILE:LINE [--callees]
                 INPUT [OFFSET-OFFSET ...]

prints the offsets of INPUT the comparisons on FILE:LINE (relative to DIR)
depend on, among the given offset ranges (default: all of INPUT).
LLVM_SYMBOLIZER names llvm-symbolizer (default: unversioned).
"""

import argparse
import os
import platform
import shutil
import subprocess
import sys
import tempfile
import threading

LABELS = 8
REPLAY_TIMEOUT_SEC = 25
START_ATTEMPTS = 3


class Taint:
    """Replays of one taint binary, and the source line of each comparison site."""

    def __init__(self, binary, root):
        self.binary = binary
        self.root = root
        self.symbolizer = os.environ.get("LLVM_SYMBOLIZER", "llvm-symbolizer")
        # DataFlowSanitizer's fixed memory layout: with the address space
        # randomization of recent kernels, about one start in six lands a mapping
        # on its shadow and crashes before main. setarch -R turns it off.
        setarch = shutil.which("setarch")
        self.launch = [setarch, platform.machine(), "-R"] if setarch else []
        self.site_line = {}  # site offset -> (file relative to root, line)
        self.replays = 0
        self._count = threading.Lock()

    def _sites(self, data, labels):
        """({test site offset: label bits}, {call site offset: label bits the callees compared})
        of one replay of `data`, byte i labelled labels[i]."""
        with self._count:
            self.replays += 1
        with tempfile.TemporaryDirectory() as tmp:
            inp, lab, out = (os.path.join(tmp, n) for n in ("input", "labels", "sites"))
            with open(inp, "wb") as fh:
                fh.write(data)
            with open(lab, "wb") as fh:
                fh.write(labels)
            env = dict(os.environ, TAINT_OUT=out, DFSAN_OPTIONS="strict_data_dependencies=0")
            # No sites file: the process died before main (see self.launch), not the harness.
            for _ in range(START_ATTEMPTS):
                try:
                    subprocess.run([*self.launch, self.binary, inp, lab], env=env,
                                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                                   timeout=REPLAY_TIMEOUT_SEC, check=False)
                except subprocess.TimeoutExpired:
                    return {}, {}
                if os.path.exists(out):
                    break
            else:
                return {}, {}
            with open(out, encoding="utf-8") as fh:
                rows = [row.split() for row in fh]
        sites = {int(r[0], 16): int(r[1]) for r in rows if len(r) == 2}
        calls = {int(r[1], 16): int(r[2]) for r in rows if len(r) == 3}
        return sites, calls

    def _lines(self, sites):
        """Symbolize the sites not seen yet; the innermost frame names a site's line."""
        new = sorted(s for s in sites if s not in self.site_line)
        if not new:
            return
        out = subprocess.run([self.symbolizer, f"--obj={self.binary}", "--functions=none"],
                             input="".join(f"0x{s:x}\n" for s in new), capture_output=True,
                             text=True, check=True).stdout
        frames = out.split("\n\n")
        for site, frame in zip(new, frames):
            loc = frame.strip().splitlines()[0] if frame.strip() else "??:0"
            path, _, rest = loc.partition(":")
            line = rest.split(":")[0]
            self.site_line[site] = (os.path.relpath(os.path.normpath(path), self.root)
                                    if path != "??" else "??", int(line) if line.isdigit() else 0)

    def depends(self, data, candidates, lines, max_replays=64, callees=False):
        """Sorted offsets among `candidates` the comparisons on `lines` ({(file, line)}) depend on,
        or with `callees` the comparisons in the functions those lines call (3 deep).

        Past max_replays, the bytes still undecided are all kept.
        """
        found, pending, replays = [], ([sorted(candidates)] if candidates else []), 0
        while pending and replays < max_replays:
            # At most LABELS / 2 runs a replay, so each is cut in two at least.
            batch, pending = pending[:LABELS // 2], pending[LABELS // 2:]
            groups = []
            for i, s in enumerate(batch):
                k = min(len(s), LABELS // len(batch) + (i < LABELS % len(batch)))
                groups += [s[j * len(s) // k:(j + 1) * len(s) // k] for j in range(k)]
            labels = bytearray(len(data))
            for bit, group in enumerate(groups):
                for o in group:
                    labels[o] = 1 << bit
            sites = self._sites(data, bytes(labels))[1 if callees else 0]
            replays += 1
            self._lines(sites)
            reached = 0
            for site, bits in sites.items():
                if self.site_line[site] in lines:
                    reached |= bits
            for bit, group in enumerate(groups):
                if not reached >> bit & 1:
                    continue
                if len(group) == 1:
                    found.extend(group)
                else:
                    pending.append(group)
        return sorted(found + [o for s in pending for o in s])


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--binary", required=True, help="taint_build.py binary")
    ap.add_argument("--app-dir", required=True, help="FILE is relative to it")
    ap.add_argument("--line", required=True, help="FILE:LINE")
    ap.add_argument("--callees", action="store_true",
                    help="the comparisons in the functions the line calls instead")
    ap.add_argument("input")
    ap.add_argument("ranges", nargs="*", help="LO-HI offset ranges, inclusive (default: all)")
    args = ap.parse_args()
    with open(args.input, "rb") as fh:
        data = fh.read()
    cands = set()
    for r in args.ranges or [f"0-{len(data) - 1}"]:
        lo, hi = (int(x, 0) for x in r.split("-"))
        cands.update(range(lo, min(hi, len(data) - 1) + 1))
    path, line = args.line.rsplit(":", 1)
    taint = Taint(os.path.realpath(args.binary), os.path.realpath(args.app_dir))
    deps = taint.depends(data, cands, {(os.path.normpath(path), int(line))}, callees=args.callees)
    print(" ".join(map(str, deps)) or "(none)", f"[{taint.replays} replays]")
    return 0


if __name__ == "__main__":
    sys.exit(main())
