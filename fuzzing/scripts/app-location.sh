# shellcheck shell=bash
# Where a campaign entry point finds the app: its own --app-dir and
# --fuzz-subdir flags, never the shell's environment.
#
# app-common.sh reads APP_DIR and APP_FUZZ_SUBDIR from the environment because
# that is how CI hands them over (cfl-build.sh, ci.dox). An interactive shell
# keeps such exports from an earlier app, and the entry points used to fall back
# on them: `--app-dir B` with APP_FUZZ_SUBDIR=tests/fuzzing left over from app A
# looked for A's layout in B and stopped with "app fuzzing directory not found".
# app-campaign.sh, sym-campaign.sh and replay-coverage.sh therefore call
# use_app_location before sourcing app-common.sh.
#
#   use_app_location CLI_APP_DIR CLI_FUZZ_SUBDIR

use_app_location() {
  local app_dir="${1}" fuzz_subdir="${2:-fuzzing}"

  if [[ -z "${app_dir}" ]]; then
    echo "error: --app-dir is required." >&2
    if [[ -n "${APP_DIR:-}" ]]; then
      echo "hint: an exported APP_DIR (${APP_DIR}) is not used; pass it as --app-dir." >&2
    fi
    return 1
  fi
  app_dir=$(realpath -m "${app_dir}")

  if [[ -n "${APP_DIR:-}" && "$(realpath -m "${APP_DIR}")" != "${app_dir}" ]]; then
    echo "  (ignoring APP_DIR=${APP_DIR} from the environment)" >&2
  fi
  if [[ -n "${APP_FUZZ_SUBDIR:-}" && "${APP_FUZZ_SUBDIR}" != "${fuzz_subdir}" ]]; then
    echo "  (ignoring APP_FUZZ_SUBDIR=${APP_FUZZ_SUBDIR} from the environment)" >&2
  fi

  APP_DIR="${app_dir}"
  APP_FUZZ_SUBDIR="${fuzz_subdir}"
  export APP_DIR APP_FUZZ_SUBDIR
}
