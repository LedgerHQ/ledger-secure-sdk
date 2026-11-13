#!/usr/bin/env python3
"""Turn a KLEE .ktest file into a harness corpus input.

The Absolution symbolic driver marks one buffer symbolic -- the whole
prefix+APDU input, named "absolution_sym_input" (see src/cgen/emit.zig). So a
.ktest's object of that name IS a corpus input, in the exact byte layout the
fuzzer consumes: no translation, just extraction.

  ktest_to_input.py <in.ktest> <out-file> [--object NAME]

Exits non-zero (and writes nothing) when the named object is absent, so a
malformed or empty test case does not silently produce a zero-byte input.
"""

import argparse
import struct
import sys

DEFAULT_OBJECT = "absolution_sym_input"
_MAGICS = (b"KTEST", b"BOUT\n")


def _read_u32(fh):
    raw = fh.read(4)
    if len(raw) != 4:
        raise ValueError("truncated ktest (expected a 4-byte integer)")
    return struct.unpack(">I", raw)[0]


def _read_blob(fh):
    size = _read_u32(fh)
    data = fh.read(size)
    if len(data) != size:
        raise ValueError("truncated ktest (object/arg shorter than its length)")
    return data


def objects(path):
    """Yield (name, bytes) for every object in a ktest file."""
    with open(path, "rb") as fh:
        magic = fh.read(5)
        if magic not in _MAGICS:
            raise ValueError(f"not a ktest file (bad magic {magic!r})")
        _read_u32(fh)                       # version
        for _ in range(_read_u32(fh)):      # command-line args
            _read_blob(fh)
        _read_u32(fh)                       # symArgvs
        _read_u32(fh)                       # symArgvLen
        for _ in range(_read_u32(fh)):      # numObjects
            name = _read_blob(fh)
            data = _read_blob(fh)
            yield name.decode("utf-8", "replace"), data


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("ktest")
    ap.add_argument("out")
    ap.add_argument("--object", default=DEFAULT_OBJECT,
                    help=f"symbolic object to extract (default: {DEFAULT_OBJECT})")
    args = ap.parse_args()

    try:
        for name, data in objects(args.ktest):
            if name == args.object:
                with open(args.out, "wb") as fh:
                    fh.write(data)
                return 0
    except (OSError, ValueError) as exc:
        print(f"error: {args.ktest}: {exc}", file=sys.stderr)
        return 1

    print(f"error: {args.ktest}: no object named {args.object!r}", file=sys.stderr)
    return 1


if __name__ == "__main__":
    sys.exit(main())
