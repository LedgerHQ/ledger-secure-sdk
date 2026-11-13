#!/usr/bin/env python3
"""Turn harness corpus inputs into KLEE seed .ktest files.

The reverse of ktest_to_input.py. A KLEE test case holds one object,
"absolution_sym_input", of exactly prefix + input-size bytes (the generated
symbolic.c's ABSOLUTION_GLOBALS_SIZE + ABSOLUTION_APDU_SIZE), and the symbolic
driver always hands the harness all input-size bytes. A libFuzzer input is
usually shorter, so a sequence-target input is rewritten as the session it
already runs, then padded with steps that never reach the app:

  [prefix][env][header][step]...[step][rejected raw step]...[rejected raw step]

- each step's length field becomes the body length the harness actually used
  (fuzz_frame_step() clamps it to max_len and to the end of the input), so
  the padding cannot lengthen the last step;
- steps past FUZZ_MAX_STEPS, which the harness ignores, are dropped;
- the padding is raw-lane steps of 0xFF bytes. Their Lc byte (0xFF) never
  matches their length, so apdu_parser() rejects them, and none is 4 bytes
  long (apdu_parser() accepts a bare 4-byte header).

Replayed natively, a seed sends the same APDUs as its source input. Under KLEE
without --windows the padding bytes stay symbolic, so KLEE can still extend the
session. Inputs
of other targets are zero-padded: their harness then sees all input-size
bytes, so the seed is a starting point rather than an exact replay.

--windows MODE (sequence targets, for a bitcode built with LEDGER_SYM_SEED_MASKS)
writes one seed per step of each session, plus one for the prefix, env and app
header. Each carries a second object, "fuzz_sym_mask": one bit per byte of the
first object, set for the bytes of that window. KLEE replays every other byte,
padding included, concretely and explores only the window
(absolution_sym_prepare() in fuzz_sequence.c):

  seed <sha1>-w1:  [prefix][env][header][step 0][STEP 1][step 2]...[padding]

Selectors and step lengths are never in a window. MODE decides the rest:
  step    P1, P2 and the whole body;
  values  the same, except that the TLV framing of a command with a [tlv.*]
          grammar stays concrete: its length prefix, tags and lengths. Values
          of the grammar's `nested` tags are split the same way, and inside
          them so is any value that splits exactly into two or more TLVs.
          Symbolic tags and lengths make KLEE fork inside the TLV parser on
          every field; symbolic values let it fork where the app reads them.

  [len 2][81 d2][01][00][81 d3][14][20 bytes]     a metadata body
          tag   len val tag   len  val           values: only "val" is symbolic

A window with no byte to explore (a body without TLV values) is not written.

--window-max N keeps at most N bytes of each window: N consecutive ones, in
offset order, from a point drawn from --shuffle-seed, the input and the window.
A window of hundreds of symbolic bytes (a whole transaction) holds symbolic
lengths that make KLEE fork on every copy, and KLEE runs its seeds side by
side, so one such seed takes the solver time of all the others.

--shuffle-seed shuffles the seeds and --max-seeds keeps the first N, so
campaigns with the same corpus explore different windows, reproducibly.

--plan PLAN (with --windows) puts the windows seed_frontier.py planned first, in
plan order, ahead of the shuffled rest, so --max-seeds keeps them: the windows
of the steps that can change a branch side the corpus never takes. A pick with
"bytes" (aimed by taint) is one seed, <sha1>-t<tag>, with those bytes symbolic,
--window-max of them at most.

--jobs J splits the seeds into OUT_DIR/0 .. OUT_DIR/J-1, one directory per
KLEE job (LEDGER_SYM_JOBS). The windows of one pick stay in the same job; each
pick, then each other seed, goes to the job with the fewest seeds so far.
Each file name starts with the seed's rank in its directory (0000-<sha1>-w2),
so name order is plan order: a runner taking one seed at a time
(LEDGER_SYM_SEED_SLICE) runs the planned ones first.

  input_to_ktest.py --manifest M [--fuzzer T] --prefix-size P --input-size N
                    [--windows MODE [--plan PLAN] [--window-max N]] [--shuffle-seed S]
                    [--max-seeds N] [--jobs J] OUT_DIR INPUT...

INPUT is a file or a directory of files (dot files are skipped). An input too
short for the prefix, env and app header is skipped (the harness ignores it);
identical seeds are written once.
"""

import argparse
import hashlib
import itertools
import json
import os
import random
import struct
import sys

from fuzz_manifest import (
    FUZZ_ENV_LEN,
    MAX_STEPS,
    RAW_LANE_SEL,
    command_rows,
    get_target,
    read_manifest,
)

OBJECT_NAME = "absolution_sym_input"
MASK_OBJECT_NAME = "fuzz_sym_mask"
WINDOW_MODES = ("step", "values")
KTEST_VERSION = 3


def _frame(rows, tail, p):
    """(control bytes, length width, body, bytes consumed) of the step at tail[p].

    Mirrors fuzz_frame_step() in fuzz_sequence.h.
    """
    left = len(tail) - p
    if tail[p] >= RAW_LANE_SEL or not rows:
        ctl, width, max_len = 1, 1, 255
    else:
        spec = rows[tail[p] % len(rows)]
        ctl, width, max_len = 3, (2 if spec["max_len"] > 255 else 1), spec["max_len"]
    if left <= ctl + width:
        # No body; P1/P2 bytes past the end read as 0, as in fuzz_run_step().
        control = tail[p:p + ctl]
        return control + bytes(ctl - len(control)), width, b"", left
    n = int.from_bytes(tail[p + ctl:p + ctl + width], "little")
    n = min(n, max_len, left - ctl - width)
    start = p + ctl + width
    return tail[p:p + ctl], width, tail[start:start + n], ctl + width + n


def session_steps(manifest, tail):
    """(env + app header, [encoded step, ...]) as the harness runs `tail`, or None."""
    head_len = FUZZ_ENV_LEN + manifest["harness"]["header_len"]
    if len(tail) < head_len:
        return None
    rows = command_rows(manifest)
    steps = []
    p = head_len
    while p < len(tail) and len(steps) < MAX_STEPS:
        control, width, body, consumed = _frame(rows, tail, p)
        steps.append(control + len(body).to_bytes(width, "little") + body)
        p += consumed
    return tail[:head_len], steps


def inert_padding(n):
    """n bytes of raw-lane steps apdu_parser() rejects."""
    out = bytearray()
    while n > 0:
        if n == 1:
            out += b"\xff"
            break
        body = min(255, n - 2)
        if body == 4:
            body = 3
        out += bytes([0xFF, body]) + b"\xff" * body
        n -= 2 + body
    return bytes(out)


def seed_bytes(data, manifest, sequence, prefix_size, input_size):
    """(seed object, encoded session steps) for one corpus input, or None if the harness ignores it."""
    prefix, tail = data[:prefix_size], data[prefix_size:]
    if len(prefix) < prefix_size:
        return None
    if not sequence:
        return prefix + tail[:input_size] + bytes(max(0, input_size - len(tail))), []
    session = session_steps(manifest, tail)
    if session is None or len(session[0]) > input_size:
        return None
    head, steps = session
    # Rewriting a step cut off inside its header can add up to 4 bytes.
    while steps and len(head) + sum(map(len, steps)) > input_size:
        steps.pop()
    body = head + b"".join(steps)
    return prefix + body + inert_padding(input_size - len(body)), steps


def _der(b, p):
    """(number, next offset) of the DER number at b[p], as lib_tlv reads tags and lengths, or None."""
    if p >= len(b):
        return None
    if not b[p] & 0x80:
        return b[p], p + 1
    n = b[p] & 0x7F
    if not 1 <= n <= 4 or p + 1 + n > len(b):
        return None
    return int.from_bytes(b[p + 1:p + 1 + n], "big"), p + 1 + n


def tlv_fields(b):
    """([(tag, length start, value start, value end), ...], parsed length) of the TLV sequence b,
    up to its first malformed field."""
    fields, p = [], 0
    while p < len(b):
        tag = _der(b, p)
        if tag is None:
            break
        length = _der(b, tag[1])
        if length is None or length[0] > 0xFFFF or length[1] + length[0] > len(b):
            break
        start, end = length[1], length[1] + length[0]
        fields.append((tag[0], tag[1], start, end))
        p = end
    return fields, p


def tlv_offsets(b, nested, inner=False):
    """(offsets in b of the TLV values, [range of each TLV length]), split as --windows values does."""
    values, lengths = [], []
    for tag, at, start, end in tlv_fields(b)[0]:
        lengths.append(range(at, start))
        value = b[start:end]
        if inner:
            sub, parsed = tlv_fields(value)
            split = len(sub) >= 2 and parsed == len(value)
        else:
            split = tag in nested
        if split:
            sub_values, sub_lengths = tlv_offsets(value, nested, inner=True)
            values.extend(start + i for i in sub_values)
            lengths.extend(range(start + r.start, start + r.stop) for r in sub_lengths)
        else:
            values.extend(range(start, end))
    return values, lengths


def _step_layout(manifest, step):
    """(P1/P2 offsets, body offset, TLV value offsets, length fields) of an encoded step.

    The value offsets are None, and there is no length field, unless the step's command has
    a [tlv.*] grammar. The length fields are ranges: the body's length prefix, then each TLV length.
    """
    rows = command_rows(manifest)
    structured = step[0] < RAW_LANE_SEL and rows
    spec = rows[step[0] % len(rows)] if structured else None
    ctl = 3 if structured else 1
    body_off = ctl + (2 if spec and spec["max_len"] > 255 else 1)
    control = list(range(1, ctl))
    if spec is None or "tlv" not in spec:
        return control, body_off, None, []
    body = step[body_off:]
    n = spec["tlv_length_prefix"]
    tlv, fields = body[n:], []
    if n and len(body) >= n:
        tlv = tlv[:int.from_bytes(body[:n], "big")]
        fields.append(range(body_off, body_off + n))
    values, lengths = tlv_offsets(tlv, set(manifest["tlv"][spec["tlv"]]["nested"]))
    at = body_off + n
    return (control, body_off, [at + i for i in values],
            fields + [range(at + r.start, at + r.stop) for r in lengths])


def window_offsets(manifest, step, mode):
    """Offsets in an encoded step of its window: P1, P2 and the body, or the body's TLV values."""
    control, body_off, values, _ = _step_layout(manifest, step)
    if mode == "step" or values is None:
        return control + list(range(body_off, len(step)))
    return control + values


def mask_bytes(size, offsets):
    """fuzz_sym_mask for a `size`-byte object: bit i % 8 of byte i // 8 set for each offset i."""
    mask = bytearray((size + 7) // 8)
    for i in offsets:
        mask[i // 8] |= 1 << (i % 8)
    return bytes(mask)


def _step_offsets(manifest, steps, prefix_size, mode):
    """[offsets in the seed object of step i's window, for each step i]."""
    out, at = [], prefix_size + FUZZ_ENV_LEN + manifest["harness"]["header_len"]
    for step in steps:
        out.append([at + o for o in window_offsets(manifest, step, mode)])
        at += len(step)
    return out


def _step_length_fields(manifest, steps, prefix_size):
    """[range of offsets in the seed object of a length prefix or TLV length, for every step]."""
    out, at = [], prefix_size + FUZZ_ENV_LEN + manifest["harness"]["header_len"]
    for step in steps:
        out.extend(range(at + r.start, at + r.stop) for r in _step_layout(manifest, step)[3])
        at += len(step)
    return out


def cap_window(offsets, window_max, rng):
    """At most window_max consecutive offsets of a window (0: all), from a point rng draws."""
    offsets = list(offsets)
    if not window_max or len(offsets) <= window_max:
        return offsets
    start = rng.randrange(len(offsets) - window_max + 1)
    return offsets[start:start + window_max]


def windows(manifest, data, steps, prefix_size, mode, window_max=0, salt=""):
    """[(name suffix, fuzz_sym_mask), ...] of one seed: one per step, then the prefix, env and header.

    salt names the draw of a capped window (see --window-max).
    """
    head = prefix_size + FUZZ_ENV_LEN + manifest["harness"]["header_len"]
    named = [(f"w{i}", offsets)
             for i, offsets in enumerate(_step_offsets(manifest, steps, prefix_size, mode)) if offsets]
    named.append(("wenv", range(head)))
    return [(suffix, mask_bytes(len(data), cap_window(offsets, window_max,
                                                      random.Random(f"{salt}-{suffix}"))))
            for suffix, offsets in named]


def ktest(objects):
    """A KLEE .ktest (version 3) holding (name, bytes) objects in order."""
    def blob(b):
        return struct.pack(">I", len(b)) + b
    return (b"KTEST" + struct.pack(">I", KTEST_VERSION)
            + struct.pack(">I", 0)                       # command-line args
            + struct.pack(">II", 0, 0)                   # symArgvs, symArgvLen
            + struct.pack(">I", len(objects))
            + b"".join(blob(name.encode()) + blob(data) for name, data in objects))


def _inputs(paths):
    for path in paths:
        if os.path.isdir(path):
            for name in sorted(os.listdir(path)):
                full = os.path.join(path, name)
                if not name.startswith(".") and os.path.isfile(full):
                    yield full
        else:
            yield path


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--manifest", required=True)
    ap.add_argument("--fuzzer", help="target name; required for a multi-target manifest")
    ap.add_argument("--prefix-size", type=int, required=True,
                    help="ABSOLUTION_GLOBALS_SIZE of the symbolic driver")
    ap.add_argument("--input-size", type=int, required=True,
                    help="ABSOLUTION_APDU_SIZE of the symbolic driver")
    ap.add_argument("--windows", choices=WINDOW_MODES,
                    help="one seed per step, plus one for the prefix/env/header (sequence targets)")
    ap.add_argument("--shuffle-seed", type=int, help="shuffle the seeds with this random seed")
    ap.add_argument("--max-seeds", type=int, help="keep the first N seeds (after shuffling)")
    ap.add_argument("--plan", help="seed_frontier.py plan whose seeds come first (needs --windows)")
    ap.add_argument("--window-max", type=int, default=0,
                    help="symbolic bytes kept per window (needs --windows; default: 0, all)")
    ap.add_argument("--jobs", type=int, default=1, help="split the seeds into OUT_DIR/<job> (default: 1, no split)")
    ap.add_argument("out_dir")
    ap.add_argument("inputs", nargs="+")
    args = ap.parse_args()

    manifest = read_manifest(args.manifest)
    sequence = bool(get_target(manifest, args.fuzzer)["target"].get("sequence"))
    if args.windows and not sequence:
        ap.error("--windows needs a sequence target")
    if args.plan and not args.windows:
        ap.error("--plan needs --windows")
    if args.window_max < 0 or (args.window_max and not args.windows):
        ap.error("--window-max needs --windows and a count of at least 0")
    if args.jobs < 1:
        ap.error("--jobs must be at least 1")
    os.makedirs(args.out_dir, exist_ok=True)

    def read_seed(path):
        with open(path, "rb") as fh:
            return seed_bytes(fh.read(), manifest, sequence, args.prefix_size, args.input_size)

    def seed_windows(data, steps, digest):
        return windows(manifest, data, steps, args.prefix_size, args.windows,
                       args.window_max, f"{args.shuffle_seed}-{digest}")

    # Planned windows first, in plan order; --max-seeds then keeps them over the shuffled rest.
    directed, planned, pick_of = [], set(), {}
    if args.plan:
        with open(args.plan, encoding="utf-8") as fh:
            picks = json.load(fh)["picks"]
        for n, pick in enumerate(picks):
            seed = read_seed(pick["input"])
            if seed is None:
                continue
            data, steps = seed
            digest = hashlib.sha1(data).hexdigest()
            if pick.get("bytes"):
                tag = hashlib.sha1(",".join(map(str, pick["bytes"])).encode()).hexdigest()[:8]
                name = f"{digest}-t{tag}.ktest"
                if name not in planned:
                    offsets = cap_window(pick["bytes"], args.window_max,
                                         random.Random(f"{args.shuffle_seed}-{digest}-t{tag}"))
                    planned.add(name)
                    pick_of[name] = n
                    directed.append((name, [(OBJECT_NAME, data),
                                            (MASK_OBJECT_NAME, mask_bytes(len(data), offsets))]))
            masks = dict(seed_windows(data, steps, digest))
            for i in pick["windows"]:
                name, mask = f"{digest}-w{i}.ktest", masks.get(f"w{i}")
                if mask is not None and name not in planned:
                    planned.add(name)
                    pick_of[name] = n
                    directed.append((name, [(OBJECT_NAME, data), (MASK_OBJECT_NAME, mask)]))

    skipped = duplicates = 0
    seen = set()
    seeds = []  # (file name, objects)
    for path in _inputs(args.inputs):
        seed = read_seed(path)
        if seed is None:
            skipped += 1
            continue
        data, steps = seed
        digest = hashlib.sha1(data).hexdigest()
        if digest in seen:
            duplicates += 1
            continue
        seen.add(digest)
        if not args.windows:
            seeds.append((f"{digest}.ktest", [(OBJECT_NAME, data)]))
            continue
        for suffix, mask in seed_windows(data, steps, digest):
            if f"{digest}-{suffix}.ktest" not in planned:
                seeds.append((f"{digest}-{suffix}.ktest",
                              [(OBJECT_NAME, data), (MASK_OBJECT_NAME, mask)]))

    total = len(directed) + len(seeds)
    if args.shuffle_seed is not None:
        random.Random(args.shuffle_seed).shuffle(seeds)
    seeds = directed + seeds
    if args.max_seeds is not None:
        seeds = seeds[:args.max_seeds]
    if args.jobs > 1 and len(seeds) < args.jobs:
        print(f"error: {len(seeds)} seed(s) for {args.jobs} jobs; each job needs one", file=sys.stderr)
        return 1
    jobs = [[] for _ in range(args.jobs)]
    for _, members in itertools.groupby(seeds, key=lambda s: pick_of.get(s[0], s[0])):
        min(jobs, key=len).extend(members)
    for k, job in enumerate(jobs):
        job_dir = os.path.join(args.out_dir, str(k)) if args.jobs > 1 else args.out_dir
        os.makedirs(job_dir, exist_ok=True)
        # The rank keeps plan order for a runner that takes seeds by name.
        for rank, (name, objects) in enumerate(job):
            with open(os.path.join(job_dir, f"{rank:04d}-{name}"), "wb") as fh:
                fh.write(ktest(objects))
    split = f" in {args.jobs} job directories" if args.jobs > 1 else ""
    print(f"{len(seeds)} of {total} seed(s) written to {args.out_dir}{split} from {len(seen)} input(s), "
          f"{min(len(directed), len(seeds))} of them directed; "
          f"{skipped} input(s) too short, {duplicates} duplicate(s)")
    return 0 if seeds else 1


if __name__ == "__main__":
    sys.exit(main())
