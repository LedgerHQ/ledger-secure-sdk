"""Shared utilities for Ledger fuzz seed corpus generators."""

import os
import re

from fuzz_manifest import FUZZ_ENV_LEN, RAW_LANE_SEL, command_row, read_manifest

SCRIPT_DIR = os.path.dirname(os.path.realpath(__file__))
FUZZ_DIR = os.path.realpath(os.path.join(SCRIPT_DIR, ".."))

STRUCTURED_LANE_THRESHOLD = 102


def get_app_dir():
    app_dir = os.environ.get("APP_DIR")
    if not app_dir:
        raise SystemExit(
            "error: APP_DIR is not set. "
            "hint: export APP_DIR=/path/to/app-boilerplate."
        )
    return app_dir




def get_fuzzer_name():
    return os.environ.get("FUZZER", "fuzz_globals")


def candidate_build_dirs():
    """Return ordered list of candidate build directories for prefix resolution."""
    candidates = [os.environ.get(v) for v in ("BUILD_DIR_FAST", "BUILD_DIR", "BUILD_DIR_COV")]
    if not any(candidates) or os.environ.get("APP_DIR"):
        app_dir = get_app_dir()
        candidates += [os.path.join(app_dir, "build", "fast"), os.path.join(app_dir, "build", "cov")]
    dirs = []
    for build_dir in candidates:
        if build_dir and build_dir not in dirs:
            dirs.append(build_dir)
    return dirs


def resolve_prefix_size(fuzzer_name=None):
    """Resolve the Absolution prefix size from env or generated fuzzer.c."""
    env_value = os.environ.get("ABSOLUTION_GLOBALS_SIZE") or os.environ.get(
        "PREFIX_SIZE"
    )
    if env_value:
        return int(env_value, 0)

    if fuzzer_name is None:
        fuzzer_name = get_fuzzer_name()

    for build_dir in candidate_build_dirs():
        generated_fuzzer = os.path.join(
            build_dir, "_absolution", fuzzer_name, "fuzzer.c"
        )
        try:
            with open(generated_fuzzer, "r", encoding="utf-8") as f:
                match = re.search(
                    r"#define ABSOLUTION_GLOBALS_SIZE (\d+)", f.read()
                )
                if match:
                    return int(match.group(1))
        except OSError:
            pass

    raise SystemExit(
        "error: could not resolve prefix size; build the fuzzer first "
        "or set ABSOLUTION_GLOBALS_SIZE/PREFIX_SIZE explicitly"
    )


def resolve_seed_prefix(prefix_size, fuzzer_name=None):
    """Read the Absolution-generated seed prefix from build output."""
    if fuzzer_name is None:
        fuzzer_name = get_fuzzer_name()

    for build_dir in candidate_build_dirs():
        seed_file = os.path.join(
            build_dir, "_absolution", fuzzer_name, "fuzzer.seed"
        )
        try:
            with open(seed_file, "rb") as f:
                seed = f.read()
            if len(seed) >= prefix_size:
                return seed[:prefix_size]
            return seed + (b"\x00" * (prefix_size - len(seed)))
        except OSError:
            continue

    return b"\x00" * prefix_size


# Framework control bytes, at the start of the harness input (see fuzz_defs.h):
#   [0] lane selector, [1] command index, [2] P1, [3] P2
CTRL_LEN = 4


def ctrl_bytes(structured, cmd_idx=0, p1=0, p2=0):
    """Build the framework control header for a seed input."""
    lane = STRUCTURED_LANE_THRESHOLD + 1 if structured else 0
    return bytes([lane & 0xFF, cmd_idx & 0xFF, p1 & 0xFF, p2 & 0xFF])


class CommandTable:
    """Encoder for sequence-target inputs (fuzz_sequence.h):

        [ env ][ app header ][ step ][ step ] ...

    Every step is checked against the manifest, so a seed can never be
    silently truncated (body over max_len) or remapped (P1/P2 outside the
    command's value set).
    """

    def __init__(self, manifest):
        self.manifest = manifest
        self.header_len = manifest["harness"]["header_len"]
        self.settings = manifest["env"]["settings"]
        self._row = command_row
        self.env_len = FUZZ_ENV_LEN
        self.raw_sel = RAW_LANE_SEL
        self._cmds = {c["name"]: c for c in manifest["commands"]}

    def env(self, ui_reject=False, crypto_fail=False, pki_fail=False, settings=(), sign_fail=False):
        """Env bytes (fuzz_env.h); `settings` are names from the manifest's
        [env].settings. `sign_fail` fails signing only, key derivation still
        succeeds."""
        bits = 0
        for s in settings:
            if s not in self.settings:
                raise ValueError(f"unknown setting '{s}'; [env].settings = {self.settings}")
            bits |= 1 << self.settings.index(s)
        return bytes([int(bool(ui_reject)),
                      int(bool(crypto_fail)) | int(bool(pki_fail)) << 1 | int(bool(sign_fail)) << 2,
                      bits & 0xFF, bits >> 8])

    def header(self, data=b""):
        if len(data) > self.header_len:
            raise ValueError(f"app header of {len(data)} bytes exceeds header_len {self.header_len}")
        return bytes(data) + bytes(self.header_len - len(data))

    def step(self, name, body=b"", p1=None, p2=None):
        """One structured step running command `name`."""
        if name not in self._cmds:
            raise ValueError(f"unknown command '{name}'")
        c = self._cmds[name]
        raw_p = []
        for key, val in (("p1", p1), ("p2", p2)):
            values = c.get(key)
            if val is None:
                raw_p.append(0)
            elif values is None:
                raw_p.append(val & 0xFF)
            elif val in values:
                raw_p.append(values.index(val))
            else:
                raise ValueError(f"{name}: {key}=0x{val:02X} is not in its value set {values}")
        if len(body) > c["max_len"]:
            raise ValueError(f"{name}: body of {len(body)} bytes exceeds max_len {c['max_len']}")
        width = 2 if c["max_len"] > 255 else 1
        return bytes([self._row(self.manifest, name), *raw_p]) + len(body).to_bytes(width, "little") + bytes(body)

    def raw(self, apdu):
        """One raw-lane step: the APDU bytes go to apdu_parser() unchanged."""
        if len(apdu) > 255:
            raise ValueError(f"raw step of {len(apdu)} bytes exceeds 255")
        return bytes([self.raw_sel, len(apdu)]) + bytes(apdu)

    def input(self, steps, env=None, header=b""):
        """A whole harness input (no Absolution prefix)."""
        return (env if env is not None else self.env()) + self.header(header) + b"".join(steps)


def load_command_table(manifest_path=None):
    """CommandTable for the manifest seeds.py runs on (LEDGER_FUZZ_MANIFEST)."""
    path = manifest_path or os.environ.get("LEDGER_FUZZ_MANIFEST")
    if not path:
        raise SystemExit("error: LEDGER_FUZZ_MANIFEST is not set")
    return CommandTable(read_manifest(path))
