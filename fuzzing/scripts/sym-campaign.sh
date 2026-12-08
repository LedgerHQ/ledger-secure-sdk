#!/usr/bin/env bash
# KLEE launcher: the symbolic counterpart to app-campaign.sh.
#
# For every manifest target with `symbolic = true`, this builds the Absolution
# `sym_<target>` bitcode and runs `sym_<target>_klee`, collects KLEE's findings
# (*.err) and test cases (*.ktest), turns each test case back into a harness
# input (the symbolic buffer is already in prefix+APDU layout, see
# ktest_to_input.py), and replays the lot through the coverage binary with
# replay-coverage.sh -- the same replay and report the libFuzzer campaign uses.
#
# KLEE needs an LLVM/clang matching the KLEE build; point LEDGER_SYM_TOOLCHAIN_BIN
# at it. The run uses the `fuzz-sym` configuration: LEDGER_SYM plus source
# coverage, so one build tree yields both the bitcode and the replay binaries.
#
#   sym-campaign.sh --app-dir DIR [--target T]... [--fuzz-subdir S]
#                   [--seeds-from DIR] [--clean] [NAME]
#
#   --seeds-from DIR  start KLEE from a libFuzzer corpus instead of from
#                     nothing: DIR is an app-campaign.sh run directory (each
#                     target uses its targets/<t>/corpus) or, with one target,
#                     a corpus directory. The inputs become .ktest seeds
#                     (input_to_ktest.py); KLEE follows them for
#                     LEDGER_SYM_SEED_TIME, then searches on its own.
#                     On a sequence target a seed is one window of one input:
#                     KLEE replays the input concretely, except one step (or
#                     the prefix, env and app header) that stays symbolic.
#                     Directed windows come first: seed_frontier.py replays the
#                     corpus, finds the branch sides it never takes, and plans
#                     the windows of the steps that can change them
#                     (klee-plan.json). The rest of the LEDGER_SYM_MAX_SEEDS
#                     windows are picked at random among those of every input;
#                     klee-seeds.txt notes the random seed, so
#                     LEDGER_SYM_SEED_SHUFFLE can repeat it.
#
#   LEDGER_SYM_TOOLCHAIN_BIN   required: clang+llvm bin dir matching KLEE
#   LEDGER_SYM_LD_LIBRARY_PATH LD_LIBRARY_PATH for that toolchain and KLEE
#   LEDGER_SYM_KLEE_COMMAND    KLEE launcher (default: klee; e.g. 'snap run klee')
#   LEDGER_SYM_MAX_TIME        KLEE --max-time per target, seconds (default: 300)
#   LEDGER_SYM_KLEE_ARGS       KLEE flags replacing the SDK defaults, e.g. to
#                              raise --max-memory (default: empty, keep them)
#   LEDGER_SYM_SEED_TIME       with --seeds-from, KLEE --seed-time in seconds
#                              (default: half of LEDGER_SYM_MAX_TIME, or of the
#                              slice with LEDGER_SYM_SEED_SLICE)
#   LEDGER_SYM_JOBS            with --seeds-from, KLEE processes per target, run
#                              side by side on their own share of the seeds and
#                              of the memory budget (default: as many as
#                              app-campaign.sh workers, at most 2). More jobs
#                              than physical cores slow every job down.
#   LEDGER_SYM_SEED_SLICE      with --seeds-from, seconds each seed runs alone in
#                              its own KLEE process, one after another in its
#                              job, instead of all of a job's seeds side by side
#                              in one (default: 60 with LEDGER_SYM_TAINT=1, else
#                              0, side by side)
#   LEDGER_SYM_MAX_SEEDS       with --seeds-from, seeds per target (default:
#                              one per LEDGER_SYM_SECONDS_PER_SEED of seed time,
#                              or of LEDGER_SYM_MAX_TIME with slices, for each
#                              job; slices run in plan order until the time is
#                              spent)
#   LEDGER_SYM_SECONDS_PER_SEED  seed time each seed gets by default (default: 10)
#   LEDGER_SYM_SEED_SHUFFLE    with --seeds-from, the random seed that picks the
#                              seeds (default: a new one per run)
#   LEDGER_SYM_SEED_WINDOWS    what a window keeps symbolic: values (default:
#                              P1, P2 and the body, TLV framing concrete), step
#                              (P1, P2 and the whole body), or off (each seed is
#                              a whole input, all of it symbolic)
#   LEDGER_SYM_WINDOW_MAX      symbolic bytes kept per window, consecutive ones
#                              drawn with LEDGER_SYM_SEED_SHUFFLE (default: 64;
#                              0: all). Side by side (LEDGER_SYM_SEED_SLICE=0),
#                              one window of a whole transaction slows all seeds
#   LEDGER_SYM_DIRECTED_SEEDS  how many of the seeds are directed windows
#                              (default: all of them; 0: none)
#   LEDGER_SYM_TAINT           aim directed seeds by taint: 1 (default) builds
#                              the target with DataFlowSanitizer (taint_build.py)
#                              and makes each pick one seed with symbolic only
#                              the bytes its target's comparisons depend on (at
#                              most LEDGER_SYM_WINDOW_MAX, or it gets windows);
#                              0 plans step windows only. Aimed seeds fork early,
#                              so they run in LEDGER_SYM_SEED_SLICE slices by
#                              default. LLVM_SYMBOLIZER names
#                              llvm-symbolizer (default: the one beside llvm-cov)
set -euo pipefail

SCRIPT_DIR=$(CDPATH='' cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
FUZZ_DIR=$(realpath -m "${SCRIPT_DIR}/..")
BOLOS_SDK="${BOLOS_SDK:-$(realpath -m "${FUZZ_DIR}/..")}"
export BOLOS_SDK

_CLI_APP_DIR=""
_CLI_FUZZ_SUBDIR=""
_CLI_TARGETS=()
_CLI_CLEAN=0
_CLI_SEEDS_FROM=""
RUN_NAME=""
while [[ $# -gt 0 ]]; do
  case "$1" in
    --app-dir) _CLI_APP_DIR="$2"; shift 2 ;;
    --app-dir=*) _CLI_APP_DIR="${1#*=}"; shift ;;
    --fuzz-subdir) _CLI_FUZZ_SUBDIR="$2"; shift 2 ;;
    --fuzz-subdir=*) _CLI_FUZZ_SUBDIR="${1#*=}"; shift ;;
    --target) _CLI_TARGETS+=("$2"); shift 2 ;;
    --target=*) _CLI_TARGETS+=("${1#*=}"); shift ;;
    --seeds-from) _CLI_SEEDS_FROM="$2"; shift 2 ;;
    --seeds-from=*) _CLI_SEEDS_FROM="${1#*=}"; shift ;;
    --clean) _CLI_CLEAN=1; shift ;;
    *) RUN_NAME="$1"; shift ;;
  esac
done

source "${SCRIPT_DIR}/app-location.sh"
use_app_location "${_CLI_APP_DIR}" "${_CLI_FUZZ_SUBDIR}" || exit 1

source "${SCRIPT_DIR}/app-common.sh"
source "${SCRIPT_DIR}/replay-coverage.sh"
# shellcheck disable=SC1091
source "${BOLOS_SDK}/fuzzing/sanitizers/load-options.sh"

if [[ -z "${LEDGER_SYM_TOOLCHAIN_BIN:-}" ]]; then
  echo "error: LEDGER_SYM_TOOLCHAIN_BIN is not set." >&2
  echo "hint: point it at the clang+llvm bin dir KLEE was built against." >&2
  exit 1
fi
LEDGER_SYM_LD_LIBRARY_PATH="${LEDGER_SYM_LD_LIBRARY_PATH:-}"
LEDGER_SYM_KLEE_COMMAND="${LEDGER_SYM_KLEE_COMMAND:-klee}"
LEDGER_SYM_MAX_TIME="${LEDGER_SYM_MAX_TIME:-300}"
LEDGER_SYM_KLEE_ARGS="${LEDGER_SYM_KLEE_ARGS:-}"
LEDGER_SYM_SEED_TIME="${LEDGER_SYM_SEED_TIME:-}"
LEDGER_SYM_SECONDS_PER_SEED="${LEDGER_SYM_SECONDS_PER_SEED:-10}"
LEDGER_SYM_SEED_SHUFFLE="${LEDGER_SYM_SEED_SHUFFLE:-$(( (RANDOM << 15) | RANDOM ))}"
LEDGER_SYM_SEED_WINDOWS="${LEDGER_SYM_SEED_WINDOWS:-values}"
LEDGER_SYM_WINDOW_MAX="${LEDGER_SYM_WINDOW_MAX:-64}"
LEDGER_SYM_TAINT="${LEDGER_SYM_TAINT:-1}"
# Aimed seeds fork early, so side by side they starve each other.
LEDGER_SYM_SEED_SLICE="${LEDGER_SYM_SEED_SLICE:-$([[ "${LEDGER_SYM_TAINT}" == "1" ]] && echo 60 || echo 0)}"
SEEDS_FROM=""
if [[ -n "${_CLI_SEEDS_FROM}" ]]; then
  SEEDS_FROM=$(realpath -m "${_CLI_SEEDS_FROM}")
  if [[ ! -d "${SEEDS_FROM}" ]]; then
    echo "error: --seeds-from ${SEEDS_FROM} is not a directory" >&2
    exit 1
  fi
fi

# True when the manifest sets flag ${2} (SYMBOLIC, SEQUENCE) for target ${1}.
target_has() {
  local t="${1}" flag="${2}"
  local -a f=()
  [[ "${IS_MULTI_TARGET}" == "1" ]] && f=(--fuzzer "${t}")
  python3 "${SCRIPT_DIR}/fuzz_manifest.py" --shell "${_APP_MANIFEST}" "${f[@]}" 2>/dev/null \
    | grep -q "^${flag}=1"
}

# Candidate targets: the CLI list (validated against the manifest) or all of them.
CANDIDATES=()
if (( ${#_CLI_TARGETS[@]} > 0 )); then
  for _t in "${_CLI_TARGETS[@]}"; do
    _found=0
    for _a in "${ALL_TARGETS[@]}"; do
      [[ "${_t}" == "${_a}" ]] && { _found=1; break; }
    done
    if [[ "${_found}" == "0" ]]; then
      echo "error: target '${_t}' not found in manifest. Available: ${ALL_TARGETS[*]}" >&2
      exit 1
    fi
    CANDIDATES+=("${_t}")
  done
else
  CANDIDATES=("${ALL_TARGETS[@]}")
fi

SYM_TARGETS=()
for _t in "${CANDIDATES[@]}"; do
  if target_has "${_t}" SYMBOLIC; then
    SYM_TARGETS+=("${_t}")
  else
    echo "  (skipping ${_t}: symbolic = false in the manifest)"
  fi
done
if (( ${#SYM_TARGETS[@]} == 0 )); then
  echo "error: none of the selected targets have symbolic = true" >&2
  exit 1
fi

RUN_NAME="${RUN_NAME:-sym-$(date -u +"%Y%m%dT%H%M%SZ")}"
BUILD_TYPE="${BUILD_TYPE:-RelWithDebInfo}"
BUILD_DIR_SYM=$(realpath -m "${BUILD_DIR_SYM:-${APP_DIR}/build/sym}")
ARTIFACTS_ROOT=$(realpath -m "${ARTIFACTS_ROOT:-${APP_DIR}/.fuzz-artifacts}")
RUN_DIR="${ARTIFACTS_ROOT}/${RUN_NAME}"
# A fixed place in the build tree, so seeded runs share one configuration.
SEED_ROOT="${BUILD_DIR_SYM}/klee-seeds"
# Exit unless variable ${1} holds a whole number of at least ${2}.
need_count() {
  local name="${1}" min="${2}"
  if [[ ! "${!name:-}" =~ ^[0-9]+$ ]] || (( ${!name} < min )); then
    echo "error: ${name} must be a whole number of at least ${min}, got '${!name:-}'" >&2
    exit 1
  fi
}
if [[ -n "${SEEDS_FROM}" ]]; then
  LEDGER_SYM_JOBS="${LEDGER_SYM_JOBS:-$(pick_default_workers)}"
  need_count LEDGER_SYM_JOBS 1
  need_count LEDGER_SYM_SEED_SLICE 0
  # A slice runs one seed: half of it follows the seed, the rest searches from
  # the states the seed left (the sides it did not take).
  _seed_span=$(( LEDGER_SYM_SEED_SLICE > 0 ? LEDGER_SYM_SEED_SLICE : LEDGER_SYM_MAX_TIME ))
  LEDGER_SYM_SEED_TIME="${LEDGER_SYM_SEED_TIME:-$(( _seed_span / 2 ))}"
  need_count LEDGER_SYM_SEED_TIME 0
  need_count LEDGER_SYM_SECONDS_PER_SEED 1
  need_count LEDGER_SYM_SEED_SHUFFLE 0
  need_count LEDGER_SYM_WINDOW_MAX 0
  case "${LEDGER_SYM_SEED_WINDOWS}" in
    values|step|off) ;;
    *) echo "error: LEDGER_SYM_SEED_WINDOWS must be values, step or off," \
            "got '${LEDGER_SYM_SEED_WINDOWS}'" >&2
       exit 1 ;;
  esac
  # Seed time 0 lets every seed run to its end, so the run time bounds it.
  _seed_budget=$(( LEDGER_SYM_SEED_TIME > 0 ? LEDGER_SYM_SEED_TIME : LEDGER_SYM_MAX_TIME ))
  if (( LEDGER_SYM_SEED_SLICE > 0 )); then
    # More than fit at a full slice each: a seed whose states all end early
    # hands its time on, and the last in plan order are the ones left out.
    _default_seeds=$(( LEDGER_SYM_MAX_TIME / LEDGER_SYM_SECONDS_PER_SEED ))
  else
    _default_seeds=$(( _seed_budget / LEDGER_SYM_SECONDS_PER_SEED ))
  fi
  _default_seeds=$(( (_default_seeds > 0 ? _default_seeds : 1) * LEDGER_SYM_JOBS ))
  LEDGER_SYM_MAX_SEEDS="${LEDGER_SYM_MAX_SEEDS:-${_default_seeds}}"
  need_count LEDGER_SYM_MAX_SEEDS "${LEDGER_SYM_JOBS}"
  LEDGER_SYM_DIRECTED_SEEDS="${LEDGER_SYM_DIRECTED_SEEDS:-${LEDGER_SYM_MAX_SEEDS}}"
  need_count LEDGER_SYM_DIRECTED_SEEDS 0
else
  if [[ "${LEDGER_SYM_JOBS:-1}" != "1" ]]; then
    echo "note: LEDGER_SYM_JOBS needs --seeds-from (unseeded jobs would all run the same search); running one" >&2
  fi
  LEDGER_SYM_JOBS=1
fi

if [[ -d "${RUN_DIR}" ]]; then
  if [[ "${OVERWRITE:-0}" == "1" ]]; then
    rm -rf "${RUN_DIR}"
  else
    echo "error: run directory already exists at ${RUN_DIR}" >&2
    exit 1
  fi
fi
mkdir -p "${ARTIFACTS_ROOT}" "${RUN_DIR}"

LLVM_PROFDATA_BIN="$(pick_llvm_profdata)"
LLVM_COV_BIN="$(pick_llvm_cov)"
check_llvm_versions "$(pick_clang)" "${LLVM_PROFDATA_BIN}" "${LLVM_COV_BIN}"

if [[ "${_CLI_CLEAN}" == "1" ]]; then
  echo "=== Cleaning symbolic build directory ==="
  rm -rf "${BUILD_DIR_SYM}"
fi

echo "=== Configuring symbolic + coverage build ==="
# fuzz-sym = LEDGER_SYM on top of the coverage build, so the same tree holds the
# sym_<t> bitcode and the coverage-instrumented replay binaries.
EXTRA_CMAKE_ARGS=(
  -D LEDGER_SYM=ON
  -D "LEDGER_SYM_TOOLCHAIN_BIN=${LEDGER_SYM_TOOLCHAIN_BIN}"
  -D "LEDGER_SYM_LD_LIBRARY_PATH=${LEDGER_SYM_LD_LIBRARY_PATH}"
  -D "LEDGER_SYM_KLEE_COMMAND=${LEDGER_SYM_KLEE_COMMAND}"
  -D "LEDGER_SYM_MAX_TIME=${LEDGER_SYM_MAX_TIME}"
  -D "LEDGER_SYM_KLEE_ARGS=${LEDGER_SYM_KLEE_ARGS}"
  -D "LEDGER_SYM_SEED_DIR=${SEEDS_FROM:+${SEED_ROOT}}"
  -D "LEDGER_SYM_SEED_TIME=${SEEDS_FROM:+${LEDGER_SYM_SEED_TIME}}"
  -D "LEDGER_SYM_JOBS=${LEDGER_SYM_JOBS}"
  -D "LEDGER_SYM_SEED_SLICE=${SEEDS_FROM:+${LEDGER_SYM_SEED_SLICE}}"
)
# Windows only make sense with seeds: unseeded, the mask would fix every byte.
if [[ -n "${SEEDS_FROM}" && "${LEDGER_SYM_SEED_WINDOWS}" != "off" ]]; then
  EXTRA_CMAKE_ARGS+=(-D LEDGER_SYM_SEED_MASKS=ON)
else
  EXTRA_CMAKE_ARGS+=(-D LEDGER_SYM_SEED_MASKS=OFF)
fi
configure_fuzz_build "${APP_DIR}" "${BUILD_DIR_SYM}" "${BUILD_TYPE}" 1

echo "=== Building bitcode + replay binaries ==="
for _t in "${SYM_TARGETS[@]}"; do
  echo "  Building sym_${_t} and ${_t}..."
  build_fuzzer_target "${BUILD_DIR_SYM}" "sym_${_t}"
  build_fuzzer_target "${BUILD_DIR_SYM}" "${_t}"
done

# The corpus target ${1} is seeded from: targets/<t>/corpus of an app-campaign.sh
# run, or --seeds-from itself when it is a plain corpus and one target runs.
seed_corpus_for() {
  local t="${1}"
  if [[ -d "${SEEDS_FROM}/targets/${t}/corpus" ]]; then
    echo "${SEEDS_FROM}/targets/${t}/corpus"
  elif [[ ! -d "${SEEDS_FROM}/targets" && ${#SYM_TARGETS[@]} -eq 1 ]]; then
    echo "${SEEDS_FROM}"
  else
    return 1
  fi
}

# Turn target ${1}'s libFuzzer corpus into KLEE seeds in SEED_ROOT/<t>, which
# sym_<t>_klee passes as --seed-dir. Notes the source in ${2}/klee-seeds.txt;
# ${3} is the coverage binary directed windows are planned with.
stage_klee_seeds() {
  local t="${1}" target_dir="${2}" cov_binary="${3}"
  local corpus sym_c prefix input_size native_prefix current_key plan_note=""
  local -a f=()
  [[ "${IS_MULTI_TARGET}" == "1" ]] && f=(--fuzzer "${t}")
  if ! corpus="$(seed_corpus_for "${t}")"; then
    echo "error: --seeds-from ${SEEDS_FROM} has no corpus for ${t} (expected targets/${t}/corpus)" >&2
    return 1
  fi
  sym_c="${BUILD_DIR_SYM}/_absolution_sym/sym_${t}/symbolic.c"
  prefix=$(grep -oP '#define ABSOLUTION_GLOBALS_SIZE \K[0-9]+' "${sym_c}")
  input_size=$(grep -oP '#define ABSOLUTION_APDU_SIZE \K[0-9]+' "${sym_c}")
  native_prefix="$(prefix_size_from_generated_fuzzer "${BUILD_DIR_SYM}" "${t}")"
  if [[ -z "${prefix}" || "${prefix}" != "${native_prefix}" ]]; then
    echo "error: ${t}: the symbolic prefix (${prefix:-?} B) differs from the fuzzer's" \
         "(${native_prefix} B), so every seed would be read shifted" >&2
    return 1
  fi
  # The key app-campaign.sh writes beside its final corpus.
  if [[ -f "${corpus}/.compat-key" ]]; then
    current_key=$(python3 "${SCRIPT_DIR}/fuzz_manifest.py" --compat-key "${_APP_MANIFEST}" \
      --prefix-size "${native_prefix}" \
      --invariant "$(generated_model_path "${BUILD_DIR_SYM}" "${t}")" "${f[@]}")
    if [[ "$(cat "${corpus}/.compat-key")" != "${current_key}" ]]; then
      echo "error: ${corpus} was made for another input layout (its .compat-key differs" \
           "from this build's); fuzz with the current build first" >&2
      return 1
    fi
  else
    echo "  [${t}] WARNING: ${corpus} has no .compat-key; assuming it matches this build" >&2
  fi
  local -a pick=(--shuffle-seed "${LEDGER_SYM_SEED_SHUFFLE}" --max-seeds "${LEDGER_SYM_MAX_SEEDS}"
                 --jobs "${LEDGER_SYM_JOBS}")
  if [[ "${LEDGER_SYM_SEED_WINDOWS}" != "off" ]] && target_has "${t}" SEQUENCE; then
    pick+=(--windows "${LEDGER_SYM_SEED_WINDOWS}" --window-max "${LEDGER_SYM_WINDOW_MAX}")
    if (( LEDGER_SYM_DIRECTED_SEEDS > 0 )); then
      local -a taint=()
      local taint_bin
      if [[ "${LEDGER_SYM_TAINT}" == "1" ]]; then
        echo "  [${t}] Building the taint binary (taint_build.py)..."
        if taint_bin=$(python3 "${SCRIPT_DIR}/taint_build.py" --build-dir "${BUILD_DIR_SYM}" \
            --target "${t}" --out "${BUILD_DIR_SYM}/_taint/${t}" 2> "${target_dir}/taint-build.log"); then
          taint=(--taint-binary "${taint_bin}" --taint-max "${LEDGER_SYM_WINDOW_MAX}")
        else
          echo "  [${t}] WARNING: no taint binary (see ${target_dir}/taint-build.log);" \
               "planning step windows only" >&2
        fi
      fi
      echo "  [${t}] Planning directed windows (replays the corpus through ${cov_binary})..."
      if ! plan_note=$(LLVM_PROFDATA="${LLVM_PROFDATA_BIN}" LLVM_COV="${LLVM_COV_BIN}" \
          LLVM_SYMBOLIZER="${LLVM_SYMBOLIZER:-${LLVM_COV_BIN/llvm-cov/llvm-symbolizer}}" \
          python3 "${SCRIPT_DIR}/seed_frontier.py" --manifest "${_APP_MANIFEST}" "${f[@]}" \
          --app-dir "${APP_DIR}" --binary "${cov_binary}" --prefix-size "${prefix}" \
          --input-size "${input_size}" --windows "${LEDGER_SYM_SEED_WINDOWS}" \
          --max "${LEDGER_SYM_DIRECTED_SEEDS}" --shuffle-seed "${LEDGER_SYM_SEED_SHUFFLE}" \
          "${taint[@]}" "${target_dir}/klee-plan.json" "${corpus}"); then
        echo "error: seed_frontier.py could not plan directed windows for ${t}" >&2
        return 1
      fi
      echo "  [${t}] ${plan_note}"
      pick+=(--plan "${target_dir}/klee-plan.json")
    fi
  fi
  rm -rf "${SEED_ROOT:?}/${t}"
  if ! python3 "${SCRIPT_DIR}/input_to_ktest.py" --manifest "${_APP_MANIFEST}" "${f[@]}" \
      --prefix-size "${prefix}" --input-size "${input_size}" "${pick[@]}" \
      "${SEED_ROOT}/${t}" "${corpus}" > "${target_dir}/klee-seeds.txt"; then
    echo "error: no KLEE seed could be made from ${corpus}" >&2
    return 1
  fi
  {
    [[ -n "${plan_note}" ]] && echo "${plan_note}"
    echo "source: ${corpus}"
    echo "picked with: ${pick[*]}"
    echo "repeat with: LEDGER_SYM_SEED_SHUFFLE=${LEDGER_SYM_SEED_SHUFFLE}" \
         "LEDGER_SYM_MAX_SEEDS=${LEDGER_SYM_MAX_SEEDS}" \
         "LEDGER_SYM_SEED_WINDOWS=${LEDGER_SYM_SEED_WINDOWS}" \
         "LEDGER_SYM_WINDOW_MAX=${LEDGER_SYM_WINDOW_MAX}" \
         "LEDGER_SYM_DIRECTED_SEEDS=${LEDGER_SYM_DIRECTED_SEEDS}" \
         "LEDGER_SYM_TAINT=${LEDGER_SYM_TAINT}" \
         "LEDGER_SYM_JOBS=${LEDGER_SYM_JOBS}" \
         "LEDGER_SYM_SEED_SLICE=${LEDGER_SYM_SEED_SLICE}"
  } >> "${target_dir}/klee-seeds.txt"
  echo "  [${t}] $(head -1 "${target_dir}/klee-seeds.txt")"
  if (( LEDGER_SYM_SEED_SLICE > 0 )); then
    echo "  [${t}] KLEE runs them one at a time, ${LEDGER_SYM_SEED_SLICE}s each, following each for ${LEDGER_SYM_SEED_TIME}s"
  else
    echo "  [${t}] KLEE follows them for ${LEDGER_SYM_SEED_TIME}s (0: until every seed has run)"
  fi
}

run_single_sym_target() {
  local target_name="${1}"
  local target_dir="${RUN_DIR}/targets/${target_name}"
  local cov_binary="${BUILD_DIR_SYM}/${target_name}"
  local klee_out="${BUILD_DIR_SYM}/_absolution_sym/sym_${target_name}/klee_out"
  local findings_dir="${target_dir}/klee"
  local corpus_dir="${target_dir}/corpus"
  local replay_profraw_dir="${target_dir}/replay-profraw"
  local replay_log="${target_dir}/replay.log"

  mkdir -p "${findings_dir}" "${corpus_dir}"

  if [[ ! -x "${cov_binary}" ]]; then
    echo "error: missing coverage binary at ${cov_binary}" >&2
    return 1
  fi

  if [[ -n "${SEEDS_FROM}" ]]; then
    stage_klee_seeds "${target_name}" "${target_dir}" "${cov_binary}" || return 1
  fi

  echo "  [${target_name}] KLEE (max-time=${LEDGER_SYM_MAX_TIME}s, ${LEDGER_SYM_JOBS} job(s))..."
  # The run target swallows KLEE's exit code (a watchdog timeout is a normal end)
  # and summarizes; it only fails if no KLEE job started.
  build_fuzzer_target "${BUILD_DIR_SYM}" "sym_${target_name}_klee"

  if [[ ! -d "${klee_out}" ]]; then
    echo "error: KLEE produced no output at ${klee_out}" >&2
    return 1
  fi

  # Job k of several writes to klee_out/<k>; its files are renamed j<k>-*, since
  # every job numbers its tests from test000001.
  local -a job_dirs=("${klee_out}") job_tags=("")
  if (( LEDGER_SYM_JOBS > 1 )); then
    job_dirs=() job_tags=()
    local k
    for (( k = 0; k < LEDGER_SYM_JOBS; k++ )); do
      [[ -d "${klee_out}/${k}" ]] || continue
      job_dirs+=("${klee_out}/${k}")
      job_tags+=("j${k}-")
    done
  fi

  # Findings are the .err files (one per distinct error path); keep them next to
  # the .ktest that triggered each so a reviewer can replay it. Each .ktest's
  # symbolic object IS a harness input; extract it into the corpus.
  local n_errs=0 n_inputs=0 i f kt base
  local -a errs
  shopt -s nullglob
  for i in "${!job_dirs[@]}"; do
    errs=("${job_dirs[i]}"/*.err)
    n_errs=$((n_errs + ${#errs[@]}))
    for f in "${errs[@]}" "${job_dirs[i]}"/*.ktest; do
      cp "${f}" "${findings_dir}/${job_tags[i]}$(basename "${f}")"
    done
    for kt in "${job_dirs[i]}"/*.ktest; do
      base="${job_tags[i]}$(basename "${kt}" .ktest)"
      if python3 "${SCRIPT_DIR}/ktest_to_input.py" "${kt}" "${corpus_dir}/${base}.bin" \
          2>>"${target_dir}/ktest.log"; then
        n_inputs=$((n_inputs + 1))
      fi
    done
  done
  shopt -u nullglob
  echo "  [${target_name}] KLEE findings: ${n_errs} error path(s)"
  echo "  [${target_name}] Recovered ${n_inputs} input(s) from KLEE test cases"

  if (( n_inputs == 0 )); then
    echo "  [${target_name}] WARNING: no replayable inputs; skipping coverage replay" >&2
    return 0
  fi

  echo "  [${target_name}] Replaying for coverage..."
  local replay_total replay_fail replay_hang
  read -r replay_total replay_fail replay_hang < <(replay_inputs "${cov_binary}" \
    "${replay_profraw_dir}" "${replay_log}" "${corpus_dir}")
  echo "  [${target_name}] Replay: ${replay_total} inputs, ${replay_fail} failures, ${replay_hang} hangs (see ${replay_log})"
}

overall_status=0
echo "=== Running symbolic campaign: ${#SYM_TARGETS[@]} target(s) ==="
for _t in "${SYM_TARGETS[@]}"; do
  echo "--- Target: ${_t} ---"
  if ! run_single_sym_target "${_t}"; then
    echo "warning: target ${_t} had failures" >&2
    overall_status=1
  fi
done

echo "=== Generating coverage report ==="
generate_coverage_report "${RUN_DIR}" "${BUILD_DIR_SYM}" "${SYM_TARGETS[@]}"

echo ""
echo "Symbolic artifacts written to ${RUN_DIR}"
echo "Coverage report: ${RUN_DIR}/report/index.html"
echo "KLEE findings per target: ${RUN_DIR}/targets/<target>/klee/*.err"
echo "Targets: ${SYM_TARGETS[*]}"

if (( overall_status != 0 )); then
  exit 1
fi
