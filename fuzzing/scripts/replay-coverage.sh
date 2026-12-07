#!/usr/bin/env bash
# Replay corpus inputs (and KLEE .ktest cases) through a coverage binary and turn
# the profiles into an llvm-cov report. One implementation, shared by both
# launchers: app-campaign.sh sources it for the libFuzzer run, sym-campaign.sh
# sources it for the KLEE run, and it also runs standalone to re-report an
# existing run directory without re-fuzzing.
#
# Both engines emit the same thing -- input files the coverage binary can replay
# -- so there is one replay path and one report, not one per engine.
#
# Sourced: defines replay_inputs() and generate_coverage_report() and returns.
# Executed: replays each target's corpus under a run directory and reports.
#
#   replay-coverage.sh --app-dir DIR --cov-build DIR --run-dir DIR \
#                      [--target T]... [--fuzz-subdir S] [--inputs-subdir NAME]

# replay_inputs <cov_binary> <profraw_dir> <log_file> <input_dir>...
# Runs every file under the input dirs through the coverage binary, writing one
# profraw per input. Echoes "<total> <failures> <hangs>" so the caller can
# report; hangs are inputs that hit the timeout and are not counted as failures.
replay_inputs() {
  local cov_binary="${1:?missing coverage binary}"
  local profraw_dir="${2:?missing profraw dir}"
  local log_file="${3:?missing log file}"
  shift 3

  mkdir -p "${profraw_dir}"
  # A rerun into the same run directory would otherwise merge stale profiles.
  find "${profraw_dir}" -maxdepth 1 -name '*.profraw' -delete
  : > "${log_file}"

  shopt -s nullglob
  local -a inputs=()
  local _d
  for _d in "$@"; do
    [[ -d "${_d}" ]] || continue
    inputs+=("${_d}"/*)
  done
  shopt -u nullglob

  # libFuzzer's own -timeout prints the stack of a hung input into the log and
  # exits 70; the outer timeout only backstops a binary that ignores it.
  local limit="${REPLAY_TIMEOUT_SEC:-${TIMEOUT_SEC:-25}}"
  local total=0 fail=0 hang=0 rc input_path input_name
  if (( ${#inputs[@]} > 0 )); then
    local -a sorted
    mapfile -t sorted < <(printf '%s\n' "${inputs[@]}" | sort)
    for input_path in "${sorted[@]}"; do
      [[ -f "${input_path}" ]] || continue
      input_name=$(basename "${input_path}")
      export LLVM_PROFILE_FILE="${profraw_dir}/${input_name}.profraw"
      total=$((total + 1))
      rc=0
      timeout -k 5 "$((limit + 10))" "${cov_binary}" -timeout="${limit}" \
        "${input_path}" >> "${log_file}" 2>&1 || rc=$?
      case "${rc}" in
        0) ;;
        70|124|137) hang=$((hang + 1)); echo "REPLAY HANG: ${input_name}" >> "${log_file}" ;;
        *) fail=$((fail + 1)); echo "REPLAY FAIL (exit ${rc}): ${input_name}" >> "${log_file}" ;;
      esac
    done
  fi
  echo "${total} ${fail} ${hang}"
}

# generate_coverage_report <run_dir> <cov_build_dir> <target>...
# Merges every profraw under <run_dir>/targets/<t>/replay-profraw and writes
# report/ (html), global-coverage.txt and key-files-coverage.txt. Needs the
# manifest-derived COVERAGE_EXCLUDE_REGEXES / KEY_FILES_REL / IS_MULTI_TARGET and
# LLVM_PROFDATA_BIN / LLVM_COV_BIN in scope (app-common.sh provides them).
generate_coverage_report() {
  local run_dir="${1:?missing run dir}"
  local cov_build="${2:?missing coverage build dir}"
  shift 2
  local -a targets=("$@")

  local -a all_profraws=()
  shopt -s nullglob
  local _t
  for _t in "${targets[@]}"; do
    all_profraws+=("${run_dir}/targets/${_t}/replay-profraw"/*.profraw)
  done
  shopt -u nullglob

  if [[ ${#all_profraws[@]} -eq 0 ]]; then
    echo "error: no profraw files found from any target" >&2
    return 1
  fi

  # A file list, not argv: a long KLEE run leaves tens of thousands of profraws,
  # past the kernel's argument size limit.
  local profraw_list="${run_dir}/profraw-inputs.txt"
  printf '%s\n' "${all_profraws[@]}" > "${profraw_list}"
  "${LLVM_PROFDATA_BIN}" merge -sparse -f "${profraw_list}" -o "${run_dir}/coverage.profdata"
  rm -f "${profraw_list}"

  local -a exclude_flags=()
  local _regex
  for _regex in "${COVERAGE_EXCLUDE_REGEXES[@]}"; do
    exclude_flags+=(--ignore-filename-regex="${_regex}")
  done

  local first_cov_bin="" _cov_path
  local -a object_flags=()
  for _t in "${targets[@]}"; do
    _cov_path="${cov_build}/${_t}"
    if [[ -z "${first_cov_bin}" ]]; then
      first_cov_bin="${_cov_path}"
    else
      object_flags+=(--object "${_cov_path}")
    fi
  done

  "${LLVM_COV_BIN}" show "${first_cov_bin}" "${object_flags[@]}" \
    -instr-profile="${run_dir}/coverage.profdata" \
    -format=html \
    "${exclude_flags[@]}" \
    -output-dir="${run_dir}/report"

  "${LLVM_COV_BIN}" report "${first_cov_bin}" "${object_flags[@]}" \
    -instr-profile="${run_dir}/coverage.profdata" \
    "${exclude_flags[@]}" \
    > "${run_dir}/global-coverage.txt"

  local -a all_key_files=() _rel
  for _t in "${targets[@]}"; do
    if [[ "${IS_MULTI_TARGET}" == "1" ]]; then
      load_target_config "${_t}"
    fi
    for _rel in "${KEY_FILES_REL[@]}"; do
      all_key_files+=("${APP_DIR}/${_rel}")
    done
  done

  if (( ${#all_key_files[@]} > 0 )); then
    "${LLVM_COV_BIN}" report "${first_cov_bin}" "${object_flags[@]}" \
      -instr-profile="${run_dir}/coverage.profdata" \
      "${all_key_files[@]}" \
      > "${run_dir}/key-files-coverage.txt"
  fi
}

# ── Standalone runner ────────────────────────────────────────────────────────
# Only when executed directly; sourcing stops above with the functions defined.
if [[ "${BASH_SOURCE[0]}" == "${0}" ]]; then
  set -euo pipefail

  SCRIPT_DIR=$(CDPATH='' cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
  FUZZ_DIR=$(realpath -m "${SCRIPT_DIR}/..")
  BOLOS_SDK="${BOLOS_SDK:-$(realpath -m "${FUZZ_DIR}/..")}"
  export BOLOS_SDK

  _CLI_APP_DIR=""
  _CLI_FUZZ_SUBDIR=""
  _CLI_TARGETS=()
  COV_BUILD=""
  RUN_DIR=""
  INPUTS_SUBDIR="corpus"
  while [[ $# -gt 0 ]]; do
    case "$1" in
      --app-dir) _CLI_APP_DIR="$2"; shift 2 ;;
      --app-dir=*) _CLI_APP_DIR="${1#*=}"; shift ;;
      --fuzz-subdir) _CLI_FUZZ_SUBDIR="$2"; shift 2 ;;
      --fuzz-subdir=*) _CLI_FUZZ_SUBDIR="${1#*=}"; shift ;;
      --target) _CLI_TARGETS+=("$2"); shift 2 ;;
      --target=*) _CLI_TARGETS+=("${1#*=}"); shift ;;
      --cov-build) COV_BUILD="$2"; shift 2 ;;
      --cov-build=*) COV_BUILD="${1#*=}"; shift ;;
      --run-dir) RUN_DIR="$2"; shift 2 ;;
      --run-dir=*) RUN_DIR="${1#*=}"; shift ;;
      --inputs-subdir) INPUTS_SUBDIR="$2"; shift 2 ;;
      --inputs-subdir=*) INPUTS_SUBDIR="${1#*=}"; shift ;;
      *) echo "error: unknown argument: $1" >&2; exit 1 ;;
    esac
  done

  source "${SCRIPT_DIR}/app-location.sh"
  use_app_location "${_CLI_APP_DIR}" "${_CLI_FUZZ_SUBDIR}" || exit 1
  if [[ -z "${COV_BUILD}" || -z "${RUN_DIR}" ]]; then
    echo "error: --cov-build and --run-dir are required." >&2
    exit 1
  fi
  COV_BUILD=$(realpath -m "${COV_BUILD}")
  RUN_DIR=$(realpath -m "${RUN_DIR}")

  source "${SCRIPT_DIR}/app-common.sh"

  TARGETS=()
  if (( ${#_CLI_TARGETS[@]} > 0 )); then
    TARGETS=("${_CLI_TARGETS[@]}")
  else
    TARGETS=("${ALL_TARGETS[@]}")
  fi

  LLVM_PROFDATA_BIN="$(pick_llvm_profdata)"
  LLVM_COV_BIN="$(pick_llvm_cov)"
  check_llvm_versions "$(pick_clang)" "${LLVM_PROFDATA_BIN}" "${LLVM_COV_BIN}"

  for _t in "${TARGETS[@]}"; do
    _cov_bin="${COV_BUILD}/${_t}"
    if [[ ! -x "${_cov_bin}" ]]; then
      echo "error: missing coverage binary at ${_cov_bin}" >&2
      exit 1
    fi
    _inputs="${RUN_DIR}/targets/${_t}/${INPUTS_SUBDIR}"
    _profraw="${RUN_DIR}/targets/${_t}/replay-profraw"
    _log="${RUN_DIR}/targets/${_t}/replay.log"
    echo "--- Replaying ${_t} (${_inputs}) ---"
    read -r _total _fail _hang < <(replay_inputs "${_cov_bin}" "${_profraw}" "${_log}" "${_inputs}")
    echo "  [${_t}] Replay: ${_total} inputs, ${_fail} failures, ${_hang} hangs"
  done

  echo "=== Generating coverage report ==="
  generate_coverage_report "${RUN_DIR}" "${COV_BUILD}" "${TARGETS[@]}"
  echo "Coverage report: ${RUN_DIR}/report/index.html"
fi
