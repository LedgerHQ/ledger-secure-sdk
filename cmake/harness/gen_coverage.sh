#!/bin/bash
# Fuzz counterpart of cmake/ut/gen_coverage.sh: turns the LLVM profiles `ctest`
# wrote under profraw/ into the same artifacts as the unit tests:
# coverage.info (LCOV), coverage/ (HTML) and coverage.xml (Cobertura).
#
# Run from the build dir by the generate_coverage target:
#   gen_coverage.sh <llvm-profdata> <llvm-cov> <ignore-regex> <fuzzer>...

set -e

profdata="$1"
cov="$2"
ignore="$3"
shift 3

shopt -s nullglob
profraws=(profraw/*.profraw)
if [ ${#profraws[@]} -eq 0 ]; then
    echo "No profiles under $(realpath .)/profraw: run ctest first." >&2
    exit 1
fi

# llvm-cov takes the first binary positionally, the others with -object.
objects=("$1")
shift
for fuzzer in "$@"; do
    objects+=(-object "${fuzzer}")
done
ignore_args=()
if [ -n "${ignore}" ]; then
    ignore_args=("-ignore-filename-regex=${ignore}")
fi

"${profdata}" merge -sparse "${profraws[@]}" -o coverage.profdata
"${cov}" export -format=lcov -instr-profile=coverage.profdata "${ignore_args[@]}" \
    "${objects[@]}" > coverage.info
echo "Generated 'coverage.info'."
"${cov}" show -format=html -output-dir=coverage -instr-profile=coverage.profdata \
    "${ignore_args[@]}" "${objects[@]}"
"${cov}" report -instr-profile=coverage.profdata "${ignore_args[@]}" "${objects[@]}" | tail -n 1

cobertura_base="${GITHUB_WORKSPACE:-$(realpath .)}"
if command -v lcov_cobertura >/dev/null; then
    lcov_cobertura coverage.info -b "${cobertura_base}" -o coverage.xml \
        || echo "lcov_cobertura failed; coverage.xml not generated"
else
    echo "lcov_cobertura not installed; coverage.xml not generated"
fi
