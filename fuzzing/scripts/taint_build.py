#!/usr/bin/env python3
"""Build a harness target with DataFlowSanitizer, for taint_probe.py.

  taint_build.py --build-dir DIR --target T --out OUT_DIR

DIR is a configured fuzz build tree (Ninja, compile_commands.json), the one
whose T binary seed_frontier.py replays. Every object T links is compiled again
from its compile command, with the sanitizer and coverage flags replaced by:

  -O0 -fno-pie -fno-omit-frame-pointer -fsanitize=dataflow
  -mllvm -dfsan-conditional-callbacks -fsanitize-coverage=trace-pc-guard,trace-cmp

then Absolution's symbol renames are applied to them as to the originals
(ApplyRedef.cmake), and they are linked with ../taint/taint_main.c (the main)
and ../taint/taint_hooks.c (the comparison and branch hooks) into OUT_DIR/T.

-O0 keeps each comparison on its own source line and on the bytes it reads:
optimized, a check of one byte can load and test a whole word. The hooks walk
the frame pointers to the call sites above each test. Non-PIE because
DataFlowSanitizer's memory layout has no room for where recent kernels load a
PIE. DataFlowSanitizer appends .dfsan to the functions it instruments, so each
--wrap=SYM of the original link becomes --wrap=SYM.dfsan.
"""

import argparse
import concurrent.futures as cf
import json
import os
import shlex
import subprocess
import sys

TAINT_DIR = os.path.join(os.path.dirname(os.path.realpath(__file__)), "..", "taint")
DROPPED = ("-fsanitize", "-fno-sanitize", "-fprofile-instr-generate", "-fcoverage-mapping", "-O")
TAINT_FLAGS = ["-O0", "-g", "-fno-pie", "-fno-omit-frame-pointer", "-fsanitize=dataflow",
               "-mllvm", "-dfsan-conditional-callbacks",
               "-fsanitize-coverage=trace-pc-guard,trace-cmp"]


def cache_value(build_dir, key):
    with open(os.path.join(build_dir, "CMakeCache.txt"), encoding="utf-8") as fh:
        for line in fh:
            if line.startswith(key + ":"):
                return line.split("=", 1)[1].strip()
    return None


def link_command(build_dir, target):
    """The argv of the command ninja links `target` with."""
    cmds = subprocess.run(["ninja", "-C", build_dir, "-t", "commands", target],
                          capture_output=True, text=True, check=True).stdout.strip().splitlines()
    # CMake wraps it as ": && LINK && :".
    parts = [p.strip() for p in cmds[-1].split("&&") if p.strip() not in ("", ":")]
    return shlex.split(parts[0])


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build-dir", required=True)
    ap.add_argument("--target", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    args = ap.parse_args()
    build, out = os.path.realpath(args.build_dir), os.path.realpath(args.out)
    os.makedirs(out, exist_ok=True)

    link = link_command(build, args.target)
    with open(os.path.join(build, "compile_commands.json"), encoding="utf-8") as fh:
        db = {os.path.normpath(os.path.join(e["directory"], e["output"])): e for e in json.load(fh)}
    redef_dir = os.path.join(build, "_absolution", args.target)
    with open(os.path.join(redef_dir, "objfiles.txt"), encoding="utf-8") as fh:
        originals = [os.path.normpath(l.strip()) for l in fh if l.strip()]
    direct = [os.path.normpath(os.path.join(build, a)) for a in link
              if a.endswith(".o") and "/redef_objs/" not in a]

    def compile_one(obj):
        entry = db[obj]
        argv = shlex.split(entry["command"])
        o = argv.index("-o")
        dst = os.path.join(out, "obj", os.path.relpath(obj, build))
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        argv[o + 1] = dst
        argv = [argv[0]] + [a for a in argv[1:] if not a.startswith(DROPPED)] + TAINT_FLAGS + ["-w"]
        r = subprocess.run(argv, cwd=entry["directory"], capture_output=True, text=True, check=False)
        return dst, r.returncode, r.stderr

    with cf.ThreadPoolExecutor(args.jobs) as ex:
        built = list(ex.map(compile_one, originals + direct))
    failed = [b for b in built if b[1]]
    for dst, _, err in failed[:3]:
        print(f"error: compiling {dst} failed:\n{err[-3000:]}", file=sys.stderr)
    if failed:
        return 1

    # Absolution's renames, on the taint objects; a function's is also listed
    # under its .dfsan name.
    obj_list = os.path.join(out, "objfiles.txt")
    with open(obj_list, "w", encoding="utf-8") as fh:
        fh.writelines(dst + "\n" for dst, _, _ in built[:len(originals)])
    redef = os.path.join(out, "fuzzer.redef")
    with open(os.path.join(redef_dir, "fuzzer.redef"), encoding="utf-8") as src, \
            open(redef, "w", encoding="utf-8") as dst:
        for line in src:
            dst.write(line)
            parts = line.split()
            if len(parts) == 3:
                dst.write(f"{parts[0]} {parts[1]}.dfsan {parts[2]}.dfsan\n")
    subprocess.run(["cmake", f"-DREDEF_FILE={redef}", f"-DOBJ_LIST_FILE={obj_list}",
                    f"-DOBJCOPY={cache_value(build, 'ABSOLUTION_OBJCOPY')}",
                    f"-DOUT_DIR={os.path.join(out, 'redef_objs')}",
                    f"-DEXPECTED_COUNT={len(originals)}", "-P",
                    os.path.join(cache_value(build, "Absolution_DIR"), "ApplyRedef.cmake")],
                   check=True, stdout=subprocess.DEVNULL)
    objs = [os.path.join(out, "redef_objs", f"{n}.o") for n in range(len(originals))]
    objs += [dst for dst, _, _ in built[len(originals):]]

    cc = link[0]
    hooks = ["-O1", "-g", "-fno-pie", "-fno-omit-frame-pointer"]
    for src, flags in (("taint_main.c", TAINT_FLAGS), ("taint_hooks.c", hooks)):
        dst = os.path.join(out, src + ".o")
        subprocess.run([cc, "-c", os.path.join(TAINT_DIR, src), "-o", dst, *flags], check=True)
        objs.append(dst)
    flags, skip = [], False
    for a in link[1:]:
        if skip:
            skip = False
        elif a == "-o":
            skip = True
        elif a.endswith(".o") or a.startswith(DROPPED):
            pass
        elif a.startswith("-Wl,--wrap="):
            flags.append(a + ".dfsan")
        else:
            flags.append(a)
    binary = os.path.join(out, args.target)
    r = subprocess.run([cc, "-no-pie", "-fsanitize=dataflow", *objs, *flags, "-o", binary],
                       cwd=build, capture_output=True, text=True, check=False)
    if r.returncode:
        print(f"error: linking {binary} failed:\n{r.stderr[-3000:]}", file=sys.stderr)
        return 1
    print(binary)
    return 0


if __name__ == "__main__":
    sys.exit(main())
