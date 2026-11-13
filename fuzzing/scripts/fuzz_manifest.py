#!/usr/bin/env python3
"""App manifest reader for the Ledger fuzz framework.

Besides per-target campaign settings, a manifest describes the app's APDU
commands ([harness], [env], [[commands]], [tlv.<name>], [oracle]). For targets built by
ledger_harness_add_app() this script turns them into the C tables the SDK
harness runs from (fuzz_sequence.h), the libFuzzer dictionary and the CMake
target list.
"""

import argparse
import hashlib
import json
import os
import re
import tomllib

#: Harness input bytes above the Absolution prefix that the campaign should offer.
#:
#: An APDU's Lc is a single byte, and fuzz_harness.h clamps cmd.lc to 255, so the
#: default entry path can never dispatch more than 255 payload bytes however large
#: -max_len is. 4 control bytes + 255 payload + slack covers it. An app whose harness
#: builds its payload from a wider tail (per-scenario slots, for instance) declares
#: what it actually reads as [target].tail_budget; bytes beyond that are inert, and
#: inert bytes are where generic mutations go to die.
DEFAULT_TAIL_BUDGET = 288

#: Sequence targets: env + a few full steps.
DEFAULT_SEQUENCE_TAIL_BUDGET = 1024
SEQUENCE_ENTRY = "ledger_harness_entry"

# Mirrors fuzz_env.h / fuzz_sequence.h.
FUZZ_ENV_LEN = 4
RAW_LANE_SEL = 0xF0
MAX_STEPS = 32

SCRIPT_DIR = os.path.dirname(os.path.realpath(__file__))
FUZZ_DIR = os.path.realpath(os.path.join(SCRIPT_DIR, ".."))


def _is_multi_target(manifest):
    return "targets" in manifest and isinstance(manifest["targets"], list)


def read_manifest(path):
    """Parse and validate a fuzz-manifest.toml file (single or multi-target)."""
    with open(path, "rb") as fh:
        manifest = tomllib.load(fh)

    if _is_multi_target(manifest):
        return _validate_multi(manifest)
    return _validate_single(manifest)


def _validate_single(manifest):
    for section in ("target", "coverage", "seeds"):
        if section not in manifest:
            raise ValueError(f"manifest missing required section: [{section}]")

    target = manifest["target"]
    if "fuzzer" not in target:
        raise ValueError("manifest [target] missing 'fuzzer'")
    if "harness_version" not in target:
        raise ValueError("manifest [target] missing 'harness_version'")

    coverage = manifest["coverage"]
    if "key_files" not in coverage:
        raise ValueError("manifest [coverage] missing 'key_files'")
    if not isinstance(coverage["key_files"], list):
        raise ValueError("manifest [coverage].key_files must be a list")

    seeds = manifest["seeds"]
    if "ins" not in seeds:
        raise ValueError("manifest [seeds] missing 'ins'")
    if not isinstance(seeds["ins"], list) or not seeds["ins"]:
        raise ValueError("manifest [seeds].ins must be a non-empty list")

    target.setdefault("tail_budget", DEFAULT_TAIL_BUDGET)
    if not isinstance(target["tail_budget"], int) or target["tail_budget"] < 1:
        raise ValueError("manifest [target].tail_budget must be a positive integer")

    manifest.setdefault("dictionary", {})
    manifest["dictionary"].setdefault("tokens", [])
    seeds.setdefault("generic", {"enabled": True})
    seeds.setdefault("custom", {"enabled": False})

    return manifest


def _is_byte(v):
    return isinstance(v, int) and not isinstance(v, bool) and 0 <= v <= 255


def _int_in(where, value, lo, hi):
    if not isinstance(value, int) or isinstance(value, bool) or not lo <= value <= hi:
        raise ValueError(f"{where} must be an integer in [{lo}, {hi}]")
    return value


def _ident(where, value):
    if not isinstance(value, str) or not value.isidentifier():
        raise ValueError(f"{where} must be a C identifier, got {value!r}")
    return value


def _validate_commands(manifest):
    """Validate [harness], [env], [oracle], [tlv.*] and [[commands]]; fill in defaults."""
    harness = manifest.setdefault("harness", {})
    _int_in("[harness].header_len", harness.setdefault("header_len", 0), 0, 4096)
    _int_in("[harness].cla", harness.setdefault("cla", 0xE0), 0, 255)

    settings = manifest.setdefault("env", {}).setdefault("settings", [])
    if not isinstance(settings, list) or len(settings) > 16:
        raise ValueError("[env].settings must be a list of at most 16 names")
    for s in settings:
        _ident("[env].settings entry", s)
    # Compared upper-cased, as the FUZZ_SETTING_<NAME> macros spell them.
    if len({s.upper() for s in settings}) != len(settings):
        raise ValueError("[env].settings has duplicate names")

    # A misspelt key would silently leave its oracle off.
    oracle = manifest.setdefault("oracle", {})
    unknown = sorted(set(oracle) - {"status_matches_sw"})
    if unknown:
        raise ValueError(f"[oracle] has unknown keys: {', '.join(unknown)}")
    if not isinstance(oracle.setdefault("status_matches_sw", False), bool):
        raise ValueError("[oracle].status_matches_sw must be true or false")

    tlvs = manifest.setdefault("tlv", {})
    for name, spec in tlvs.items():
        _ident(f"[tlv.{name}] name", name)
        tags = spec.get("tags")
        if not isinstance(tags, list) or not tags:
            raise ValueError(f"[tlv.{name}].tags must be a non-empty list of [tag, min, max]")
        for t in tags:
            if (not isinstance(t, list) or len(t) != 3 or not all(_is_byte(v) for v in t)
                    or t[1] > t[2]):
                raise ValueError(f"[tlv.{name}].tags entry {t!r} must be [tag, min_len, max_len]")
        nested = spec.setdefault("nested", [])
        if (not isinstance(nested, list) or not all(_is_byte(v) for v in nested)
                or not set(nested) <= {t[0] for t in tags}):
            raise ValueError(f"[tlv.{name}].nested must list tags of [tlv.{name}].tags")

    names = set()
    for i, c in enumerate(manifest.setdefault("commands", [])):
        where = f"[[commands]][{i}]"
        name = _ident(f"{where}.name", c.get("name"))
        if name.upper() in names:
            raise ValueError(f"{where}: duplicate command name '{name}'")
        names.add(name.upper())
        _int_in(f"{where}.ins", c.get("ins"), 0, 255)
        _int_in(f"{where}.cla", c.setdefault("cla", harness["cla"]), 0, 255)
        for key in ("p1", "p2"):
            if key in c and (not isinstance(c[key], list) or not c[key] or len(c[key]) > 255
                             or not all(_is_byte(v) for v in c[key])):
                raise ValueError(f"{where}.{key} must be a non-empty list of at most 255 bytes")
        if not isinstance(c.setdefault("data", True), bool):
            raise ValueError(f"{where}.data must be true or false")
        _int_in(f"{where}.max_len", c.setdefault("max_len", 255), 0, 0xFFFF)
        _int_in(f"{where}.weight", c.setdefault("weight", 1), 1, RAW_LANE_SEL)
        if "tlv" in c and c["tlv"] not in tlvs:
            raise ValueError(f"{where}.tlv '{c['tlv']}' has no [tlv.{c['tlv']}] section")
        _int_in(f"{where}.tlv_length_prefix", c.setdefault("tlv_length_prefix", 0), 0, 2)
        if c["tlv_length_prefix"] and "tlv" not in c:
            raise ValueError(f"{where}.tlv_length_prefix needs a tlv grammar")
        if "chunk" in c:
            if (not isinstance(c["chunk"], list) or len(c["chunk"]) != 2
                    or not all(_is_byte(v) for v in c["chunk"])):
                raise ValueError(f"{where}.chunk must be [first_p1, next_p1]")
            if c["max_len"] <= 255:
                raise ValueError(f"{where}.chunk needs max_len > 255")

    rows = sum(c["weight"] for c in manifest["commands"])
    if rows > RAW_LANE_SEL:
        raise ValueError(f"[[commands]] weights add up to {rows} table rows; at most "
                         f"{RAW_LANE_SEL} fit below the raw-lane selector")


def _parse_hex(where, text):
    try:
        return bytes.fromhex(text.replace(" ", ""))
    except (AttributeError, ValueError):
        raise ValueError(f"{where} must be a hex string, got {text!r}") from None


def _validate_multi(manifest):
    targets = manifest["targets"]
    if not targets:
        raise ValueError("manifest [[targets]] array is empty")

    harness_version = manifest.get("harness_version",
                                   manifest.get("sdk", {}).get("harness_version"))
    if harness_version is None:
        raise ValueError("multi-target manifest missing top-level 'harness_version' or [sdk].harness_version")

    _validate_commands(manifest)
    has_commands = bool(manifest["commands"])
    header_len = manifest["harness"]["header_len"]

    seen = set()
    for i, t in enumerate(targets):
        if "fuzzer" not in t:
            raise ValueError(f"[[targets]][{i}] missing 'fuzzer'")
        name = t["fuzzer"]
        if name in seen:
            raise ValueError(f"duplicate fuzzer name '{name}' in [[targets]]")
        seen.add(name)

        t.setdefault("harness_version", str(harness_version))
        t.setdefault("key_files", [])
        t.setdefault("dictionary", {})
        t["dictionary"].setdefault("tokens", [])
        t.setdefault("harness", f"harness/{name}.c")
        t.setdefault("invariant", "")
        t.setdefault("must_reach", [])

        # A manifest with [[commands]] builds its targets through the SDK
        # harness unless they opt out (library targets with their own entry).
        sequence = t.setdefault("sequence", has_commands)
        if sequence:
            if not has_commands:
                raise ValueError(f"target '{name}' is a sequence target but the manifest has no [[commands]]")
            t.setdefault("entry", SEQUENCE_ENTRY)
            t.setdefault("tail_budget", DEFAULT_SEQUENCE_TAIL_BUDGET + header_len)
            t.setdefault("symbolic", True)
            t["_setup"] = [_parse_hex(f"target '{name}' setup[{j}]", s)
                           for j, s in enumerate(t.setdefault("setup", []))]
            for j, apdu in enumerate(t["_setup"]):
                if not 4 <= len(apdu) <= 5 + 255:
                    raise ValueError(f"target '{name}' setup[{j}] is not a short APDU ({len(apdu)} bytes)")
            seeds = t.setdefault("seeds", {})
        else:
            t.setdefault("entry", "fuzz_entry")
            t.setdefault("tail_budget", DEFAULT_TAIL_BUDGET)
            t.setdefault("symbolic", False)
            seeds = t.setdefault("seeds", {"ins": [0x01]})
        # KLEE explores the same input space libFuzzer mutates, so the two lanes compare.
        t.setdefault("sym_input_size", t["tail_budget"])
        seeds.setdefault("generic", {"enabled": True})
        seeds.setdefault("custom", {"enabled": False})
        seeds.setdefault("inputs", [])
        _int_in(f"target '{name}' tail_budget", t["tail_budget"], 1, 1 << 20)
        _int_in(f"target '{name}' sym_input_size", t["sym_input_size"], 1, 1 << 16)
        conv = t.setdefault("sym_conv_files", [])
        if not isinstance(conv, list) or not all(isinstance(f, str) and f and "/" not in f
                                                 for f in conv):
            raise ValueError(f"target '{name}' sym_conv_files must be a list of file basenames")

    manifest.setdefault("coverage", {})
    manifest["coverage"].setdefault("exclude_regexes", [])

    return manifest


def list_targets(manifest):
    """Return list of fuzzer names."""
    if _is_multi_target(manifest):
        return [t["fuzzer"] for t in manifest["targets"]]
    return [manifest["target"]["fuzzer"]]


def _raw_target(manifest, fuzzer_name):
    for t in manifest["targets"]:
        if t["fuzzer"] == fuzzer_name:
            return t
    available = [t["fuzzer"] for t in manifest["targets"]]
    raise ValueError(f"fuzzer '{fuzzer_name}' not found in [[targets]]; available: {available}")


def get_target(manifest, fuzzer_name=None):
    """Return a normalised single-target view (fuzzer_name required for multi-target)."""
    if not _is_multi_target(manifest):
        return {
            "target": manifest["target"],
            "coverage": manifest["coverage"],
            "seeds": manifest["seeds"],
            "dictionary": manifest.get("dictionary", {"tokens": []}),
        }

    if fuzzer_name is None:
        raise ValueError("multi-target manifest requires --fuzzer NAME")

    t = _raw_target(manifest, fuzzer_name)
    return {
        "target": {
            "fuzzer": t["fuzzer"],
            "harness_version": t["harness_version"],
            "tail_budget": t["tail_budget"],
            "sequence": t["sequence"],
            "symbolic": t["symbolic"],
            "must_reach": t["must_reach"],
            "setup": t.get("_setup", []),
        },
        "coverage": {
            "key_files": t["key_files"],
            "exclude_regexes": manifest["coverage"]["exclude_regexes"],
        },
        "seeds": t["seeds"],
        "dictionary": t["dictionary"],
    }


def get_manifest_dir(manifest_path):
    """Return the directory containing the manifest (the fuzzing subdir)."""
    return os.path.dirname(os.path.realpath(manifest_path))


# ── Command table ───────────────────────────────────────────────────────────


def command_rows(manifest):
    """The generated fuzz_cmd_table, one entry per row (weights duplicate rows)."""
    rows = []
    for c in manifest.get("commands", []):
        rows.extend([c] * c["weight"])
    return rows


def command_row(manifest, name):
    """First table row of command `name` (its step selector)."""
    for i, c in enumerate(command_rows(manifest)):
        if c["name"] == name:
            return i
    raise ValueError(f"unknown command '{name}'")


def format_signature(manifest):
    """Hash of everything that decides how a harness input is read."""
    rows = [[c["name"], c["cla"], c["ins"], c.get("p1"), c.get("p2"), c["max_len"], c["data"],
             c.get("chunk")] for c in command_rows(manifest)]
    blob = json.dumps([FUZZ_ENV_LEN, RAW_LANE_SEL, MAX_STEPS,
                       manifest["harness"]["header_len"], manifest["env"]["settings"], rows])
    return hashlib.sha256(blob.encode("utf-8")).hexdigest()


_GEN_BANNER = "/* Generated by fuzz_manifest.py from {src}. Do not edit. */\n"


def _c_bytes(data):
    return ", ".join(f"0x{b:02X}" for b in data)


def gen_tables(manifest, fuzzer_name, manifest_path, out_c, out_h):
    """Write fuzz_commands.gen.c / .h for one sequence target."""
    t = _raw_target(manifest, fuzzer_name)
    if not t["sequence"]:
        raise ValueError(f"target '{fuzzer_name}' is not a sequence target")
    src = os.path.basename(manifest_path)

    c = [_GEN_BANNER.format(src=src), '#include "fuzz_sequence.h"', ""]
    for name, spec in manifest["tlv"].items():
        c.append(f"static const tlv_tag_info_t fuzz_tlv_{name}_tags[] = {{")
        c.extend(f"    {{0x{tag:02X}, {lo}, {hi}}}," for tag, lo, hi in spec["tags"])
        c.append("};")
        c.append(f"static const tlv_fuzz_config_t fuzz_tlv_{name} = TLV_CFG(fuzz_tlv_{name}_tags);")
    for cmd in manifest["commands"]:
        for key in ("p1", "p2"):
            if key in cmd:
                c.append(f"static const uint8_t fuzz_{key}_{cmd['name']}[] = {{{_c_bytes(cmd[key])}}};")
    c.append("")
    c.append("const fuzz_cmd_t fuzz_cmd_table[] = {")
    for cmd in command_rows(manifest):
        n = cmd["name"]
        f = [f'.name = "{n}"', f".cla = 0x{cmd['cla']:02X}", f".ins = 0x{cmd['ins']:02X}"]
        for k in ("p1", "p2"):
            if k in cmd:
                f += [f".{k}_values = fuzz_{k}_{n}", f".{k}_count = {len(cmd[k])}"]
        f.append(f".max_len = {cmd['max_len']}")
        if cmd["data"]:
            f.append(".flags = FUZZ_CMD_HAS_DATA")
        if "tlv" in cmd:
            f += [f".tlv = &fuzz_tlv_{cmd['tlv']}", f".tlv_length_prefix = {cmd['tlv_length_prefix']}"]
        if "chunk" in cmd:
            f += [".chunked = true", f".chunk_p1_first = 0x{cmd['chunk'][0]:02X}",
                  f".chunk_p1_next = 0x{cmd['chunk'][1]:02X}"]
        c.append("    {" + ", ".join(f) + "},")
    c.append("};")
    c.append("const size_t fuzz_cmd_count = sizeof(fuzz_cmd_table) / sizeof(fuzz_cmd_table[0]);")
    c.append(f"const size_t fuzz_app_header_len = {manifest['harness']['header_len']};")
    c.append("")
    setup = t["_setup"]
    for j, apdu in enumerate(setup):
        c.append(f"static const uint8_t fuzz_setup_{j}[] = {{{_c_bytes(apdu)}}};")
    if setup:
        c.append("const fuzz_apdu_bytes_t fuzz_setup_table[] = {")
        c.extend(f"    {{fuzz_setup_{j}, sizeof(fuzz_setup_{j})}}," for j in range(len(setup)))
        c.append("};")
    else:
        c.append("const fuzz_apdu_bytes_t fuzz_setup_table[1] = {{NULL, 0}};")
    c.append(f"const size_t fuzz_setup_count = {len(setup)};")
    status_sw = "true" if manifest["oracle"]["status_matches_sw"] else "false"
    c.append(f"const bool fuzz_oracle_status_matches_sw = {status_sw};")

    h = ["#pragma once", _GEN_BANNER.format(src=src)]
    h.append(f"#define FUZZ_APP_HEADER_LEN {manifest['harness']['header_len']}u")
    h.append("")
    h.append("/* First fuzz_cmd_table row (step selector) of each command. */")
    h.extend(f"#define FUZZ_CMD_{cmd['name'].upper()} {command_row(manifest, cmd['name'])}u"
             for cmd in manifest["commands"])
    if manifest["env"]["settings"]:
        h.append("")
        h.append("/* fuzz_env_t.settings bits, in [env].settings order. */")
        h.extend(f"#define FUZZ_SETTING_{s.upper()} (1u << {i})"
                 for i, s in enumerate(manifest["env"]["settings"]))

    _write_if_changed(out_c, "\n".join(c) + "\n")
    _write_if_changed(out_h, "\n".join(h) + "\n")


def _write_if_changed(path, text):
    try:
        with open(path, "r", encoding="utf-8") as fh:
            if fh.read() == text:
                return
    except OSError:
        pass
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, "w", encoding="utf-8") as fh:
        fh.write(text)


def _cmake_quote(value):
    return '"' + str(value).replace("\\", "\\\\").replace('"', '\\"') + '"'


def cmake_export(manifest, manifest_path):
    """CMake `set()` lines describing every target, for ledger_harness_add_app()."""
    base = get_manifest_dir(manifest_path)
    lines = [f"set(LEDGER_HARNESS_TARGETS {_cmake_quote(';'.join(list_targets(manifest)))})",
             "set(LEDGER_HARNESS_COVERAGE_EXCLUDE "
             f"{_cmake_quote('|'.join(manifest['coverage']['exclude_regexes']))})"]
    for t in manifest["targets"]:
        p = f"LEDGER_HARNESS_{t['fuzzer']}_"
        inv = os.path.join(base, t["invariant"]) if t["invariant"] else ""
        custom = t["seeds"]["custom"]
        script = custom.get("script", "") if custom.get("enabled") else ""
        script = os.path.join(base, script) if script and os.path.isfile(os.path.join(base, script)) else ""
        for key, value in (("SEQUENCE", "ON" if t["sequence"] else "OFF"),
                           ("HARNESS", os.path.join(base, t["harness"])),
                           ("ENTRY", t["entry"]),
                           ("INVARIANT", inv),
                           ("SYMBOLIC", "ON" if t["symbolic"] else "OFF"),
                           ("SYM_INPUT_SIZE", t["sym_input_size"]),
                           ("SYM_CONV_FILES", ";".join(t["sym_conv_files"])),
                           ("SEED_SCRIPT", script),
                           ("MUST_REACH", ";".join(t["must_reach"]))):
            lines.append(f"set({p}{key} {_cmake_quote(value)})")
    return "\n".join(lines) + "\n"


# ── Campaign helpers ────────────────────────────────────────────────────────


def shell_export(view):
    """Return shell-sourceable variable assignments from a target view."""
    target = view["target"]
    coverage = view["coverage"]

    lines = []
    lines.append(f'FUZZER="{target["fuzzer"]}"')
    lines.append(f'TAIL_BUDGET={target.get("tail_budget", DEFAULT_TAIL_BUDGET)}')
    lines.append(f'SEQUENCE={1 if target.get("sequence") else 0}')
    lines.append(f'SYMBOLIC={1 if target.get("symbolic") else 0}')

    key_files = [f'"{f}"' for f in coverage.get("key_files", [])]
    lines.append(f'KEY_FILES_REL=({" ".join(key_files)})')

    exclude_regexes = [f"'{r}'" for r in coverage.get("exclude_regexes", [])]
    lines.append(f'COVERAGE_EXCLUDE_REGEXES=({" ".join(exclude_regexes)})')

    must_reach = [f'"{f}"' for f in target.get("must_reach", [])]
    lines.append(f'MUST_REACH=({" ".join(must_reach)})')

    return "\n".join(lines)


def _dict_escape(data):
    return "".join(f"\\x{b:02X}" for b in data)


def write_dictionary(view, output_path, manifest=None):
    """Write a LibFuzzer dictionary file from manifest tokens.

    Sequence targets also get one empty step per command (selector, P1 = P2 = 0,
    a zero length field of the command's width), so libFuzzer's dictionary
    insertion can splice whole new steps into a session.
    """
    lines = []
    if manifest is not None and view["target"].get("sequence"):
        for cmd in manifest["commands"]:
            sel = command_row(manifest, cmd["name"])
            step = bytes([sel, 0, 0]) + bytes(2 if cmd["max_len"] > 255 else 1)
            lines.append(f'step_{cmd["name"].lower()}="{_dict_escape(step)}"')
    for tok in view.get("dictionary", {}).get("tokens", []):
        lines.append(f'{tok.get("name", "token")}="{tok.get("value", "")}"')
    _write_if_changed(output_path, "\n".join(lines) + "\n")


#: `.source_file` in the tuned model is the path the build saw. Its directory
#: names the checkout, so only the file name goes into the key: it still tells
#: apart static globals that share a name.
_SOURCE_FILE_RE = re.compile(rb'(\.source_file\s*=\s*")([^"]*)(")')


def _model_bytes(invariant_path):
    with open(invariant_path, "rb") as fh:
        data = fh.read()
    return _SOURCE_FILE_RE.sub(
        lambda m: m.group(1) + os.path.basename(m.group(2)) + m.group(3), data)


def compute_compat_key(prefix_size, invariant_path, view, manifest=None):
    """Compute the compatibility key for corpus versioning."""
    hasher = hashlib.sha256()
    hasher.update(str(prefix_size).encode("utf-8"))

    inv_hash = hashlib.sha256()
    try:
        inv_hash.update(_model_bytes(invariant_path))
    except OSError:
        inv_hash.update(b"<missing>")
    hasher.update(inv_hash.hexdigest().encode("utf-8"))

    hasher.update(view["target"]["fuzzer"].encode("utf-8"))
    hasher.update(str(view["target"]["harness_version"]).encode("utf-8"))
    if manifest is not None and view["target"].get("sequence"):
        hasher.update(format_signature(manifest).encode("utf-8"))

    return hasher.hexdigest()


def main():
    # argparse rather than a hand-rolled loop: the loop dropped anything it did not
    # recognise into a "rest" list, so a misspelled --fuzzer was silently ignored and
    # a multi-target manifest happily answered for the default target with exit 0.
    ap = argparse.ArgumentParser(description=__doc__)
    mode = ap.add_mutually_exclusive_group(required=True)
    mode.add_argument("--list-targets", action="store_true", help="print every target name")
    mode.add_argument("--multi-target", action="store_true",
                      help="print 1 for a [[targets]] manifest (even with one entry), 0 for [target]")
    mode.add_argument("--shell", action="store_true", help="print shell assignments to eval")
    mode.add_argument("--dict", action="store_true", help="write the LibFuzzer dictionary to OUTPUT")
    mode.add_argument("--compat-key", action="store_true", help="print the corpus compatibility key")
    mode.add_argument("--gen-tables", action="store_true",
                      help="write the target's fuzz_commands.gen.c to OUTPUT (and .h beside it)")
    mode.add_argument("--cmake", action="store_true", help="write the CMake target list to OUTPUT")
    ap.add_argument("manifest")
    ap.add_argument("output", nargs="?", help="destination path, for --dict/--gen-tables/--cmake")
    ap.add_argument("--fuzzer", help="target name; required for a multi-target manifest")
    ap.add_argument("--prefix-size", type=int, help="Absolution prefix size (--compat-key)")
    ap.add_argument("--invariant", help="path to the .zon model (--compat-key)")
    args = ap.parse_args()

    manifest = read_manifest(args.manifest)
    multi = _is_multi_target(manifest)

    if args.list_targets:
        for name in list_targets(manifest):
            print(name)
        return

    if args.multi_target:
        print(1 if multi else 0)
        return

    if args.cmake or args.gen_tables:
        if not multi:
            ap.error("--cmake/--gen-tables need a multi-target manifest")
        if args.output is None:
            ap.error("an output path is required")
        if args.cmake:
            _write_if_changed(args.output, cmake_export(manifest, args.manifest))
        else:
            if not args.output.endswith(".c"):
                ap.error("--gen-tables output must end in .c")
            gen_tables(manifest, args.fuzzer, args.manifest, args.output, args.output[:-2] + ".h")
        return

    view = get_target(manifest, args.fuzzer)

    if args.shell:
        print(shell_export(view))
    elif args.dict:
        if args.output is None:
            ap.error("--dict requires an output path")
        write_dictionary(view, args.output, manifest if multi else None)
        print(f"Wrote dictionary to {args.output}")
    else:
        if args.prefix_size is None:
            ap.error("--compat-key requires --prefix-size")
        invariant_path = args.invariant
        if invariant_path is None:
            inv_dir = os.path.join(get_manifest_dir(args.manifest), "invariants")
            invariant_path = os.path.join(inv_dir, f"{view['target']['fuzzer']}.zon")
            if not os.path.exists(invariant_path):
                invariant_path = os.path.join(inv_dir, "fuzz_globals.zon")
        print(compute_compat_key(args.prefix_size, invariant_path, view, manifest if multi else None))


if __name__ == "__main__":
    main()
