#!/usr/bin/env bash
# Reads {ubsan,asan}-options.env and exports them as the colon-separated strings the sanitizer runtimes expect.

_sanitizers_dir="$(CDPATH='' cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"

_join_kv() {
  awk '/^#/{next} /^[[:space:]]*$/{next} {print}' "$1" | paste -sd: -
}

if [[ -f "${_sanitizers_dir}/ubsan-options.env" ]]; then
  UBSAN_OPTIONS="$(_join_kv "${_sanitizers_dir}/ubsan-options.env")"
  if [[ -f "${_sanitizers_dir}/ubsan-suppressions.txt" ]]; then
    UBSAN_OPTIONS="${UBSAN_OPTIONS}:suppressions=${_sanitizers_dir}/ubsan-suppressions.txt"
  fi
  export UBSAN_OPTIONS
fi

if [[ -f "${_sanitizers_dir}/asan-options.env" ]]; then
  ASAN_OPTIONS="$(_join_kv "${_sanitizers_dir}/asan-options.env")"
  export ASAN_OPTIONS
fi

# The sanitizer report runs a symbolizer, and with DEBUGINFOD_URLS set (Ubuntu
# exports it system-wide) that symbolizer tries to download debug info for every
# library in the stack. Offline or behind a proxy each lookup waits out a network
# timeout, so a crashing input prints the report header and then sits for tens of
# seconds or more: workers and replays look hung. The fuzz binaries carry their
# own DWARF, so nothing is lost by turning it off.
export DEBUGINFOD_URLS=

unset _sanitizers_dir _join_kv
