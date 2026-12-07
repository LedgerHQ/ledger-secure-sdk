#!/usr/bin/env python3
"""Generate a target's seed corpus from its fuzz manifest.

    seeds.py <manifest.toml> <output_dir> [--fuzzer NAME] [--build-dir DIR] [--clean]

Sources, any of which a manifest may switch off:

  generic  built here: sequence targets get one seed per [[commands]] entry,
           library targets one per `seeds.ins` code
  inputs   sequence targets: `seeds.inputs`, explicit sessions (see below)
  custom   an app-supplied script named by `seeds.custom.script`

A seed is laid out exactly like any other fuzzer input:

    [ Absolution prefix ][ harness input ]

The harness input is env + app header + steps for sequence targets
(fuzz_sequence.h), control bytes + payload for library targets (fuzz_defs.h).
The prefix is left as the neutral template Absolution generated: seeds carry no
hand-written global state, since domain-constrained prefix bytes are selectors
into an allowed-value table rather than the values themselves.

An explicit input, in the target's manifest block:

    [[targets.seeds.inputs]]
    name  = "sign_after_setup"
    env   = { ui_reject = false, settings = ["blind_signing"] }   # optional
    header = "00ff"                                                # optional
    steps = [ { cmd = "SIGN", p1 = 0x00, body = "0102" }, { raw = "e0060000" } ]
"""

import argparse
import os
import shutil
import subprocess
import sys

SCRIPT_DIR = os.path.dirname(os.path.realpath(__file__))
sys.path.insert(0, SCRIPT_DIR)

from fuzz_manifest import read_manifest, get_manifest_dir, get_target, MAX_STEPS  # noqa: E402  # pylint: disable=wrong-import-position
from fuzz_seed_utils import (  # noqa: E402  # pylint: disable=wrong-import-position
    CommandTable,
    ctrl_bytes,
    resolve_prefix_size,
    resolve_seed_prefix,
)

#: INS codes assumed when a manifest declares none.
DEFAULT_INS_CODES = list(range(0, 16))


def generate_generic_seeds(output_dir, ins_codes, fuzzer_name):
    """Library targets: three seeds per INS code (raw lane, structured lane, empty payload)."""
    prefix_size = resolve_prefix_size(fuzzer_name)
    prefix = resolve_seed_prefix(prefix_size, fuzzer_name)
    n_ins = max(len(ins_codes), 1)
    written = 0

    for i, ins in enumerate(ins_codes):
        # Raw lane: the payload is the APDU body itself.
        raw = bytes((0x42 + j * 7 + i * 13) & 0xFF for j in range(256))
        # Structured lane: the payload feeds whatever builders the app installs.
        structured = bytes((0x55 + j * 11 + i * 19) & 0xFF for j in range(512))

        for name, blob in (
            (f"raw_ins_{ins:02x}", ctrl_bytes(False, i % n_ins, i * 37, i * 53 + 1) + raw),
            (f"structured_ins_{ins:02x}", ctrl_bytes(True, i % n_ins, i * 29, i * 41) + structured),
            # Control bytes and nothing else, to exercise the empty-payload paths.
            (f"minimal_ins_{ins:02x}", ctrl_bytes(i % 2 == 0, i % n_ins)),
        ):
            with open(os.path.join(output_dir, name), "wb") as fh:
                fh.write(prefix + blob)
            written += 1

    print(f"Generated {written} seed corpus files in {output_dir} (prefix size {prefix_size})")


def _der(v):
    return bytes([v]) if v < 0x80 else bytes([0x81, v])


def example_body(manifest, cmd):
    """A plausible body: a minimal TLV for commands with a grammar, else a pattern."""
    if "tlv" in cmd:
        tlv = b"".join(_der(tag) + _der(lo) + bytes(lo)
                       for tag, lo, _ in manifest["tlv"][cmd["tlv"]]["tags"])
        n = cmd["tlv_length_prefix"]
        # The prefix has to hold len(tlv), and prefix plus TLV have to fit max_len.
        room = cmd["max_len"] - n
        if n:
            room = min(room, (1 << (8 * n)) - 1)
        tlv = tlv[:max(room, 0)]
        body = (len(tlv).to_bytes(n, "big") if n else b"") + tlv
    else:
        body = bytes((0x41 + 7 * j) & 0xFF for j in range(32))
    return body[: cmd["max_len"]] if cmd["data"] else b""


def sequence_seeds(manifest, view):
    """(name, harness input) pairs for a sequence target."""
    table = CommandTable(manifest)
    seeds = []
    if view["seeds"]["generic"].get("enabled", True):
        for cmd in manifest["commands"]:
            n = cmd["name"]
            p1 = cmd["p1"][0] if "p1" in cmd else None
            p2 = cmd["p2"][0] if "p2" in cmd else None
            seeds.append((f"cmd_{n.lower()}", table.input([table.step(n, example_body(manifest, cmd), p1, p2)])))
            seeds.append((f"empty_{n.lower()}", table.input([table.step(n, b"", p1, p2)])))
        session = [table.step(c["name"]) for c in manifest["commands"][:MAX_STEPS]]
        seeds.append(("session_all_commands", table.input(session)))
        first = manifest["commands"][0]
        seeds.append(("raw_lane", table.input([table.raw(bytes([first["cla"], first["ins"], 0, 0, 0]))])))

    for i, spec in enumerate(view["seeds"]["inputs"]):
        name = spec.get("name", f"input_{i}")
        try:
            steps = []
            for s in spec.get("steps", []):
                if "raw" in s:
                    steps.append(table.raw(bytes.fromhex(s["raw"])))
                else:
                    steps.append(table.step(s["cmd"], bytes.fromhex(s.get("body", "")),
                                            s.get("p1"), s.get("p2")))
            env = table.env(**spec["env"]) if "env" in spec else None
            seeds.append((name, table.input(steps, env, bytes.fromhex(spec.get("header", "")))))
        except (KeyError, TypeError, ValueError) as exc:
            raise SystemExit(f"error: seeds.inputs '{name}': {exc}") from None
    return seeds


def resolve_custom_script(script, manifest_path):
    """Locate a manifest-declared custom seed script, or return None."""
    for base in (get_manifest_dir(manifest_path), os.environ.get("APP_DIR"), SCRIPT_DIR):
        if base:
            candidate = os.path.join(base, script)
            if os.path.isfile(candidate):
                return candidate
    return None


def run_custom_script(script, manifest_path, output_dir, fuzzer_name):
    """Run an app's own seed generator as a subprocess."""
    script_path = resolve_custom_script(script, manifest_path)
    if script_path is None:
        print(f"warning: custom seed script not found at {script}", file=sys.stderr)
        return False

    # Point the child at *this* SDK's scripts rather than letting it guess from
    # BOLOS_SDK, and name the target so its resolve_prefix_size() reads the right
    # generated fuzzer instead of falling back to the "fuzz_globals" default.
    env = dict(os.environ, LEDGER_FUZZ_SCRIPTS=SCRIPT_DIR, LEDGER_FUZZ_MANIFEST=manifest_path)
    if fuzzer_name:
        env["FUZZER"] = fuzzer_name

    # Output is inherited, not captured: a custom generator's progress and its
    # tracebacks then appear in real time. Flush first -- the child writes to the
    # same descriptor, so anything still sitting in our buffer would otherwise be
    # printed after it whenever stdout is a pipe rather than a terminal.
    sys.stdout.flush()
    code = subprocess.run([sys.executable, script_path, output_dir], env=env, check=False).returncode
    sys.stdout.flush()
    if code != 0:
        print(f"warning: custom seed script exited {code}", file=sys.stderr)
    return code == 0


def count_files(directory):
    return sum(1 for e in os.scandir(directory) if e.is_file()) if os.path.isdir(directory) else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("manifest")
    ap.add_argument("output_dir")
    ap.add_argument("--fuzzer", help="target name; required for a multi-target manifest")
    ap.add_argument("--build-dir", help="CMake build dir holding _absolution/<fuzzer>/")
    ap.add_argument("--clean", action="store_true", help="empty output_dir first")
    args = ap.parse_args()

    manifest_path = os.path.realpath(args.manifest)
    output_dir = args.output_dir
    if args.build_dir:
        # Only the build that runs this command: candidate_build_dirs() would also
        # search a campaign shell's exported BUILD_DIR_FAST (first) and BUILD_DIR_COV.
        for var in ("BUILD_DIR_FAST", "BUILD_DIR_COV"):
            os.environ.pop(var, None)
        os.environ["BUILD_DIR"] = os.path.realpath(args.build_dir)
    if args.clean and os.path.isdir(output_dir):
        shutil.rmtree(output_dir)
    os.makedirs(output_dir, exist_ok=True)

    manifest = read_manifest(manifest_path)
    view = get_target(manifest, args.fuzzer)
    seeds_cfg = view["seeds"]
    # The resolved target's fuzzer name works for single- and multi-target
    # manifests alike; the raw --fuzzer argument is only a fallback.
    resolved_fuzzer = view.get("target", {}).get("fuzzer") or args.fuzzer

    before = count_files(output_dir)

    if view["target"].get("sequence"):
        seeds = sequence_seeds(manifest, view)
        if seeds:
            prefix_size = resolve_prefix_size(resolved_fuzzer)
            prefix = resolve_seed_prefix(prefix_size, resolved_fuzzer)
            for name, blob in seeds:
                with open(os.path.join(output_dir, name), "wb") as fh:
                    fh.write(prefix + blob)
            print(f"Generated {len(seeds)} sequence seeds in {output_dir} (prefix size {prefix_size})")
    elif seeds_cfg.get("generic", {}).get("enabled", True):
        print("--- Generic seeds ---")
        generate_generic_seeds(output_dir, seeds_cfg.get("ins") or DEFAULT_INS_CODES, resolved_fuzzer)

    custom_cfg = seeds_cfg.get("custom", {})
    if custom_cfg.get("enabled", False):
        print("--- Custom seeds ---")
        script = custom_cfg.get("script")
        if script:
            if not run_custom_script(script, manifest_path, output_dir, resolved_fuzzer) and args.clean:
                sys.exit(1)
        else:
            print("warning: seeds.custom.enabled but no script configured", file=sys.stderr)

    after = count_files(output_dir)
    print(f"Total seeds in {output_dir}: {after} (+{after - before} new)")


if __name__ == "__main__":
    main()
