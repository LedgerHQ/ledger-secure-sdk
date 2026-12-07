#######################################################################
#                         LedgerHarness setup                         #
#######################################################################
# Fuzzing (libFuzzer) of SDK-based apps, with
# Absolution generating the state model. See USAGE.md, section 2.
include_guard()

set(LEDGER_HARNESS_DIR ${CMAKE_CURRENT_LIST_DIR})
get_filename_component(LEDGER_FUZZ_DIR "${LEDGER_HARNESS_DIR}/../fuzzing" ABSOLUTE)

if(NOT EXISTS "${LEDGER_FUZZ_DIR}/include/fuzz_mutator.h")
  message(FATAL_ERROR "SDK fuzz headers not found at ${LEDGER_FUZZ_DIR}/include/")
endif()

include(${LEDGER_HARNESS_DIR}/harness/absolution.cmake)
include(${LEDGER_HARNESS_DIR}/harness/wraps.cmake)

# Mirrors BUILD_UNIT_TESTS: an app's root CMakeLists.txt adds its fuzz directory
# with if(BUILD_FUZZERS) add_subdirectory(tests/fuzzing). A fuzz directory built
# on its own includes this module directly, hence ON.
option(BUILD_FUZZERS "Build the targets of ledger_harness_add_app()" ON)

# Optional grammar-aware mutator source apps add to SOURCES to opt in.
set(LEDGER_FUZZ_TLV_MUTATOR_SOURCE "${LEDGER_FUZZ_DIR}/mock/tlv_mutator.c"
    CACHE PATH "TLV grammar-aware mutator source")

# APP_BUILD_PATH points at the app root, where `make list-defines` and the glyph
# glob run.
if(NOT APP_BUILD_PATH)
  get_filename_component(APP_BUILD_PATH "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
  message(STATUS "LedgerHarness: APP_BUILD_PATH not set, using ${APP_BUILD_PATH}")
endif()

option(LEDGER_FUZZ_HOSTMEM
  "Also build <target>_hostmem for sequence targets (lib_alloc on host malloc, so ASan sees each chunk)" ON)

set(LEDGER_FUZZ_SDK_ZERO_SYMBOLS      "${LEDGER_FUZZ_DIR}/invariants/sdk-zero-symbols.txt")
set(LEDGER_FUZZ_SEQUENCE_ZERO_SYMBOLS "${LEDGER_FUZZ_DIR}/invariants/sequence-zero-symbols.txt")

# Resolves the -fsanitize= set: mirror CFL's CFLAGS/LIB_FUZZING_ENGINE, else the SANITIZER var, else fuzzer,address; mirroring stops clang rejecting conflicting sanitizer combos.
function(_ledger_harness_resolve_sanitizers out_var)
  set(_san "")
  if(DEFINED ENV{LIB_FUZZING_ENGINE})
    set(_cflags "$ENV{CFLAGS} $ENV{CXXFLAGS}")
    if(_cflags MATCHES "-fsanitize=([a-zA-Z0-9_,-]+)")
      set(_san_raw "${CMAKE_MATCH_1}")
      string(REPLACE "," ";" _san_list "${_san_raw}")
      list(REMOVE_ITEM _san_list "fuzzer" "fuzzer-no-link")
      list(JOIN _san_list "," _san_clean)
      if(_san_clean)
        set(_san "fuzzer,${_san_clean}")
      endif()
    endif()
    if(NOT _san)
      set(_san "fuzzer")
    endif()
  elseif(DEFINED SANITIZER AND NOT SANITIZER STREQUAL "")
    if(SANITIZER STREQUAL "coverage")
      set(_san "fuzzer,address")
    else()
      set(_san "fuzzer,${SANITIZER}")
    endif()
  else()
    set(_san "fuzzer,address")
  endif()
  set(${out_var} "${_san}" PARENT_SCOPE)
endfunction()

# Cache the resolved default once so every call site shares it; per-target overrides still pass SANITIZERS explicitly.
_ledger_harness_resolve_sanitizers(_LEDGER_FUZZ_DEFAULT_SANITIZERS)
set(LEDGER_FUZZ_DEFAULT_SANITIZERS "${_LEDGER_FUZZ_DEFAULT_SANITIZERS}"
    CACHE STRING "Sanitizer set passed to absolution_add_fuzzer() by default")
unset(_LEDGER_FUZZ_DEFAULT_SANITIZERS)

#######################################################################
#                         ledger_harness_init                         #
#######################################################################
# Call once after project(), like ledger_unit_tests_init(): enables CTest,
# defaults the build type, resolves Absolution and adds the SDK fuzz libraries
# (the secure_sdk target).
macro(ledger_harness_init)
  enable_testing()
  if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "RelWithDebInfo")
  endif()
  _ledger_harness_resolve_absolution()
  add_subdirectory(
    ${LEDGER_FUZZ_DIR}
    ${CMAKE_CURRENT_BINARY_DIR}/ledger-secure-sdk
    EXCLUDE_FROM_ALL)
  find_package(Absolution REQUIRED CONFIG)
endmacro()

#######################################################################
#                              helpers                                #
#######################################################################
# Writes `content` to `path` if it does not exist yet, so Absolution refines it on first build.
function(ledger_harness_bootstrap_file path content)
  if(EXISTS "${path}")
    return()
  endif()
  get_filename_component(_dir "${path}" DIRECTORY)
  file(MAKE_DIRECTORY "${_dir}")
  file(WRITE "${path}" "${content}")
  message(STATUS "LedgerHarness: bootstrapped ${path}")
endfunction()

# Collect every directory containing a header under the given roots, so an app's
# internal includes resolve without restating its source layout.
function(ledger_harness_collect_include_dirs out_var)
  set(_headers "")
  foreach(_root ${ARGN})
    file(GLOB_RECURSE _found CONFIGURE_DEPENDS "${_root}/*.h")
    list(APPEND _headers ${_found})
  endforeach()
  set(_dirs "")
  foreach(_h ${_headers})
    get_filename_component(_d "${_h}" DIRECTORY)
    list(APPEND _dirs "${_d}")
  endforeach()
  if(_dirs)
    list(REMOVE_DUPLICATES _dirs)
  endif()
  set(${out_var} "${_dirs}" PARENT_SCOPE)
endfunction()

#######################################################################
#                   ledger_harness_harden_fuzz_target                 #
#######################################################################
# Mitigations every Absolution-generated fuzzer needs, applied to the exported
# target (set_source_files_properties() is directory-scoped and misses the TU
# created inside absolution_add_fuzzer()). The generated TU overestimates global
# alignment and emits aligned memset/memcpy vector stores that SIGSEGV on
# weaker-aligned real globals, so drop those builtins; its global discovery can
# also pick up libc's stdio externs as weak byte arrays that shadow the real
# streams (libFuzzer Printf() null-derefs), so neutralise <stdio.h> and rename them.
function(ledger_harness_harden_fuzz_target target)
  target_compile_options(${target} PRIVATE "-fno-builtin-memset" "-fno-builtin-memcpy")

  # Absolution's state-prefix size, compiled in as data (see harness/EmitPrefixSize.cmake).
  # A normal build dependency: absolution runs, the file is rewritten only if the
  # number changed, one object recompiles, relink.
  set(_lf_fuzzer_c "${${target}_FUZZER_C}")
  if(NOT _lf_fuzzer_c)
    set(_lf_fuzzer_c "${CMAKE_CURRENT_BINARY_DIR}/_absolution/${target}/fuzzer.c")
  endif()
  set(_lf_prefix_c "${CMAKE_CURRENT_BINARY_DIR}/_absolution/${target}/fuzz_prefix_size.c")
  add_custom_command(
    OUTPUT "${_lf_prefix_c}"
    COMMAND "${CMAKE_COMMAND}"
            -D "FUZZER_C=${_lf_fuzzer_c}"
            -D "OUT=${_lf_prefix_c}"
            -P "${LEDGER_HARNESS_DIR}/harness/EmitPrefixSize.cmake"
    DEPENDS "${_lf_fuzzer_c}"
    COMMENT "[ledger-harness] state-prefix size for ${target}"
    VERBATIM)
  target_sources(${target} PRIVATE "${_lf_prefix_c}")
  # Wrapped rather than shadowed, so none depends on link order.
  foreach(_w ${LEDGER_FUZZ_WRAPS})
    target_link_options(${target} PRIVATE "-Wl,--wrap=${_w}")
  endforeach()
  target_compile_definitions(${target} PRIVATE
    "_STDIO_H=1"
    "stdin=absltn_libc_stdin"
    "stdout=absltn_libc_stdout"
    "stderr=absltn_libc_stderr"
    "sys_nerr=absltn_libc_sys_nerr"
    "sys_errlist=absltn_libc_sys_errlist")
endfunction()

# <target>_hostmem: the same objects as <target> (its sources include the
# copies Absolution's redef step renames), relinked with lib_alloc routed to
# host malloc, plus the allocator's block table (fuzz_host_mem.h). Only the
# harness-side files recompile.
function(_ledger_harness_add_hostmem_variant target)
  set(_variant "${target}_hostmem")
  get_target_property(_srcs ${target} SOURCES)
  add_executable(${_variant} ${_srcs} "${LEDGER_FUZZ_DIR}/src/fuzz_host_mem.c")
  foreach(_p INCLUDE_DIRECTORIES COMPILE_DEFINITIONS COMPILE_OPTIONS LINK_OPTIONS LINK_LIBRARIES)
    get_target_property(_v ${target} ${_p})
    if(_v)
      set_property(TARGET ${_variant} PROPERTY ${_p} "${_v}")
    endif()
  endforeach()
  foreach(_w ${LEDGER_FUZZ_HOSTMEM_WRAPS})
    target_link_options(${_variant} PRIVATE "-Wl,--wrap=${_w}")
  endforeach()
  add_dependencies(${_variant} ${target}_redef)
endfunction()

# App zero list and overrides default to invariants/zero-symbols.txt and
# invariants/domain-overrides.txt beside the app's CMakeLists.txt; the SDK
# policy (plus the sequence one for sequence targets) is always applied, as
# lenient lists since not every app links every SDK global.
macro(_ledger_harness_model_defaults p)
  # Absolution refines the model file but needs one to exist; it is gitignored.
  if(${p}_INVARIANT)
    ledger_harness_bootstrap_file("${${p}_INVARIANT}" ".{}\n")
  endif()
  if(NOT ${p}_ZERO_SYMBOLS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/invariants/zero-symbols.txt")
    set(${p}_ZERO_SYMBOLS "${CMAKE_CURRENT_SOURCE_DIR}/invariants/zero-symbols.txt")
  endif()
  if(NOT ${p}_DOMAIN_OVERRIDES AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/invariants/domain-overrides.txt")
    set(${p}_DOMAIN_OVERRIDES "${CMAKE_CURRENT_SOURCE_DIR}/invariants/domain-overrides.txt")
  endif()
  list(PREPEND ${p}_LENIENT_ZERO_SYMBOLS "${LEDGER_FUZZ_SDK_ZERO_SYMBOLS}")
  if(${p}_SEQUENCE)
    list(APPEND ${p}_LENIENT_ZERO_SYMBOLS "${LEDGER_FUZZ_SEQUENCE_ZERO_SYMBOLS}")
  endif()
endmacro()

#######################################################################
#                    ledger_harness_add_fuzz_target                   #
#######################################################################
# Convenience wrapper over absolution_add_fuzzer() for the shape Ledger apps
# share; auto-resolves SANITIZERS when omitted. EXTRA_SOURCES are linked into
# the fuzzer but never sampled. HOSTMEM also builds <NAME>_hostmem.
function(ledger_harness_add_fuzz_target)
  cmake_parse_arguments(F
    "HOSTMEM;SEQUENCE"
    "NAME;HARNESS;ENTRY;INVARIANT;SANITIZERS"
    "SOURCES;EXTRA_SOURCES;INCLUDE_DIRECTORIES;COMPILE_DEFINITIONS;ZERO_SYMBOLS;LENIENT_ZERO_SYMBOLS;DOMAIN_OVERRIDES"
    ${ARGN})

  if(NOT F_NAME)
    set(F_NAME fuzz_globals)
  endif()
  if(NOT F_HARNESS)
    set(F_HARNESS "${CMAKE_CURRENT_SOURCE_DIR}/harness/fuzz_dispatcher.c")
  endif()
  if(NOT F_ENTRY)
    set(F_ENTRY fuzz_entry)
  endif()
  if(NOT F_SANITIZERS)
    set(F_SANITIZERS "${LEDGER_FUZZ_DEFAULT_SANITIZERS}")
  endif()
  _ledger_harness_model_defaults(F)
  message(STATUS "LedgerHarness: ${F_NAME} using -fsanitize=${F_SANITIZERS}")

  absolution_add_fuzzer(
    NAME                 ${F_NAME}
    TARGETS              ${F_SOURCES}
    EXTRA_SOURCES        ${F_EXTRA_SOURCES}
    HARNESS              ${F_HARNESS}
    ENTRY                ${F_ENTRY}
    INVARIANT            ${F_INVARIANT}
    ZERO_SYMBOLS         ${F_ZERO_SYMBOLS}
    LENIENT_ZERO_SYMBOLS ${F_LENIENT_ZERO_SYMBOLS}
    DOMAIN_OVERRIDES     ${F_DOMAIN_OVERRIDES}
    SANITIZERS           ${F_SANITIZERS}
    INCLUDE_DIRECTORIES  ${F_INCLUDE_DIRECTORIES}
    COMPILE_DEFINITIONS  ${F_COMPILE_DEFINITIONS}
    LINK_LIBRARIES       secure_sdk
    # Harnesses restore production state over the sampled one (g_chain_config,
    # swap flags) and sessions drive it forward, so the globals end outside the
    # sampled domain by design.
    NO_POST_CHECK
  )

  ledger_harness_harden_fuzz_target(${F_NAME})
  if(F_HOSTMEM)
    _ledger_harness_add_hostmem_variant(${F_NAME})
  endif()
  set(${F_NAME}_SEED_FILE "${${F_NAME}_SEED_FILE}" PARENT_SCOPE)
  set(${F_NAME}_FUZZER_C  "${${F_NAME}_FUZZER_C}"  PARENT_SCOPE)
endfunction()

#######################################################################
#                        ledger_harness_add_app                       #
#######################################################################
# Builds every target of an app's fuzz manifest:
#
#   ledger_harness_add_app(
#       MANIFEST            fuzz-manifest.toml
#       SOURCES             ${APP_SOURCES}        # sampled by Absolution
#       INCLUDE_DIRECTORIES ${APP_INCLUDE_DIRS}
#       COMPILE_DEFINITIONS ...)
#
# Sequence targets (the manifest has [[commands]]) run on the SDK harness
# (fuzzing/src/fuzz_sequence.c) with the command tables generated from the
# manifest; the others keep their own entry. Per target, under
# ${CMAKE_CURRENT_BINARY_DIR}/_ledger_harness/<target>/:
#   fuzz_commands.gen.c/.h  (sequence targets, configure time)
#   <target>.dict           libFuzzer dictionary (configure time)
#   seeds/                  seed corpus (build time, needs the Absolution prefix)
# plus <target>_hostmem (LEDGER_FUZZ_HOSTMEM).
#
# Like ledger_unit_tests_add_test(), each target is registered with CTest:
# <target>_seeds replays the seeds (a crash fails it) and <target>_selftest runs
# fuzzing/scripts/selftest.py. With FUZZ_ENABLE_SOURCE_COVERAGE, the replays
# write LLVM profiles that the generate_coverage target turns into a report.
function(ledger_harness_add_app)
  if(NOT BUILD_FUZZERS)
    return()
  endif()
  cmake_parse_arguments(H
    ""
    "MANIFEST"
    "SOURCES;INCLUDE_DIRECTORIES;COMPILE_DEFINITIONS"
    ${ARGN})
  if(NOT H_MANIFEST)
    set(H_MANIFEST "${CMAKE_CURRENT_SOURCE_DIR}/fuzz-manifest.toml")
  endif()
  get_filename_component(_manifest "${H_MANIFEST}" ABSOLUTE)
  find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)

  set(_scripts "${LEDGER_FUZZ_DIR}/scripts")
  set(_gen_dir "${CMAKE_CURRENT_BINARY_DIR}/_ledger_harness")
  set(_profraw_dir "${CMAKE_BINARY_DIR}/profraw")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${_manifest}" "${_scripts}/fuzz_manifest.py")

  # Manifest -> CMake, tables and dictionaries, at configure time: they depend
  # on the manifest only, and editing it re-runs this step on the next build.
  macro(_lh_manifest)
    execute_process(
      COMMAND "${Python3_EXECUTABLE}" "${_scripts}/fuzz_manifest.py" ${ARGN}
      RESULT_VARIABLE _rc ERROR_VARIABLE _err OUTPUT_QUIET)
    if(NOT _rc EQUAL 0)
      message(FATAL_ERROR "fuzz_manifest.py ${ARGN} failed:\n${_err}")
    endif()
  endmacro()
  _lh_manifest(--cmake "${_manifest}" "${_gen_dir}/targets.cmake")
  include("${_gen_dir}/targets.cmake")

  # Stale profiles of a previous build would skew the report.
  if(NOT TEST ledger_harness_clean_profiles)
    add_test(NAME ledger_harness_clean_profiles
             COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_profraw_dir}")
    set_tests_properties(ledger_harness_clean_profiles PROPERTIES
      FIXTURES_SETUP ledger_harness_profiles)
  endif()

  # A sanitizer report symbolizes its stack; with DEBUGINFOD_URLS set the
  # symbolizer fetches debug info over the network and a crashing test sits on
  # network timeouts instead of failing (see sanitizers/load-options.sh).
  set(_san_env "DEBUGINFOD_URLS=")

  set(_cov_bins "")
  foreach(_t ${LEDGER_HARNESS_TARGETS})
    set(_dir "${_gen_dir}/${_t}")
    set(_p "LEDGER_HARNESS_${_t}_")
    _lh_manifest(--dict "${_manifest}" "${_dir}/${_t}.dict" --fuzzer ${_t})

    set(_fuzz_extra "")
    set(_incs ${H_INCLUDE_DIRECTORIES})
    set(_seq "")
    set(_hostmem "")
    if(${_p}SEQUENCE)
      _lh_manifest(--gen-tables "${_manifest}" "${_dir}/fuzz_commands.gen.c" --fuzzer ${_t})
      set(_fuzz_extra "${LEDGER_FUZZ_DIR}/src/fuzz_sequence.c" "${_dir}/fuzz_commands.gen.c"
        "${LEDGER_FUZZ_DIR}/src/fuzz_sequence_mutator.c"
        "${LEDGER_FUZZ_TLV_MUTATOR_SOURCE}")
      list(APPEND _incs "${_dir}")
      set(_seq SEQUENCE)
      if(LEDGER_FUZZ_HOSTMEM)
        set(_hostmem HOSTMEM)
      endif()
    endif()

    ledger_harness_add_fuzz_target(
      NAME                ${_t}
      HARNESS             "${${_p}HARNESS}"
      ENTRY               ${${_p}ENTRY}
      INVARIANT           "${${_p}INVARIANT}"
      SOURCES             ${H_SOURCES}
      EXTRA_SOURCES       ${_fuzz_extra}
      INCLUDE_DIRECTORIES ${_incs}
      COMPILE_DEFINITIONS ${H_COMPILE_DEFINITIONS}
      ${_seq} ${_hostmem})

    # Seeds embed the Absolution prefix, so they follow the generated fuzzer.
    set(_stamp "${_dir}/seeds.stamp")
    add_custom_command(
      OUTPUT "${_stamp}"
      COMMAND "${CMAKE_COMMAND}" -E env "APP_DIR=${APP_BUILD_PATH}"
              "${Python3_EXECUTABLE}" "${_scripts}/seeds.py" "${_manifest}" "${_dir}/seeds"
              --fuzzer ${_t} --build-dir "${CMAKE_CURRENT_BINARY_DIR}" --clean
      COMMAND "${CMAKE_COMMAND}" -E touch "${_stamp}"
      DEPENDS "${_manifest}" "${${_t}_SEED_FILE}" ${${_p}SEED_SCRIPT}
              "${_scripts}/seeds.py" "${_scripts}/fuzz_seed_utils.py" "${_scripts}/fuzz_manifest.py"
      COMMENT "[ledger-harness] seed corpus for ${_t}"
      VERBATIM)
    add_custom_target(${_t}_seeds ALL DEPENDS "${_stamp}")

    foreach(_exe ${_t} ${_t}_hostmem)
      if(TARGET ${_exe})
        add_test(NAME ${_exe}_seeds COMMAND ${_exe} -runs=0 "${_dir}/seeds")
        set_tests_properties(${_exe}_seeds PROPERTIES
          FIXTURES_REQUIRED ledger_harness_profiles
          ENVIRONMENT "LLVM_PROFILE_FILE=${_profraw_dir}/${_exe}-%p.profraw;${_san_env}")
        # Unlike $<TARGET_FILE>, these add no build dependency: generate_coverage
        # reads the binaries ctest ran, it must not relink them.
        list(APPEND _cov_bins "$<TARGET_FILE_DIR:${_exe}>/$<TARGET_FILE_NAME:${_exe}>")
      endif()
    endforeach()
    if(${_p}SEQUENCE OR ${_p}MUST_REACH)
      set(_canary "")
      # Only ASan reports the canary's one-byte heap overflow.
      if(TARGET ${_t}_hostmem AND LEDGER_FUZZ_DEFAULT_SANITIZERS MATCHES "address")
        set(_canary --canary $<TARGET_FILE:${_t}_hostmem>)
      endif()
      # `= enum <T>` overrides are checked against the model Absolution generated
      # for this build, so a hand-written list can't drift behind the enum.
      set(_enum "")
      set(_overrides "${CMAKE_CURRENT_SOURCE_DIR}/invariants/domain-overrides.txt")
      if(EXISTS "${_overrides}")
        set(_enum --enum-model "${CMAKE_CURRENT_BINARY_DIR}/_absolution/${_t}/fuzzer.c.zon"
                  --overrides "${_overrides}")
      endif()
      add_test(NAME ${_t}_selftest
               COMMAND "${Python3_EXECUTABLE}" "${_scripts}/selftest.py"
                       $<TARGET_FILE:${_t}> "${_dir}/seeds"
                       --must-reach ${${_p}MUST_REACH} ${_canary} ${_enum})
      set_tests_properties(${_t}_selftest PROPERTIES ENVIRONMENT "${_san_env}")
    endif()
  endforeach()

  if(FUZZ_ENABLE_SOURCE_COVERAGE AND _cov_bins AND NOT TARGET generate_coverage)
    # llvm-profdata reads only profiles from its own LLVM release.
    string(REGEX MATCH "^[0-9]+" _llvm "${CMAKE_C_COMPILER_VERSION}")
    get_filename_component(_cc_dir "${CMAKE_C_COMPILER}" DIRECTORY)
    find_program(LEDGER_HARNESS_LLVM_PROFDATA NAMES llvm-profdata-${_llvm} llvm-profdata HINTS "${_cc_dir}")
    find_program(LEDGER_HARNESS_LLVM_COV NAMES llvm-cov-${_llvm} llvm-cov HINTS "${_cc_dir}")
    # Like the unit-test report, only app sources count: not the SDK, the
    # build dir (generated syscalls, Absolution TUs) or the fuzz harness.
    set(_exclude "/fuzzing/(harness|mock|src|include)/")
    get_filename_component(_sdk_dir "${LEDGER_HARNESS_DIR}/.." ABSOLUTE)
    foreach(_d "${_sdk_dir}" "${CMAKE_BINARY_DIR}")
      string(REGEX REPLACE "([][+.*()^$?|\\\\{}])" "\\\\\\1" _d "${_d}")
      string(APPEND _exclude "|^${_d}/")
    endforeach()
    if(LEDGER_HARNESS_COVERAGE_EXCLUDE)
      string(APPEND _exclude "|${LEDGER_HARNESS_COVERAGE_EXCLUDE}")
    endif()
    add_custom_target(generate_coverage
      COMMAND "${LEDGER_HARNESS_DIR}/harness/gen_coverage.sh"
              "${LEDGER_HARNESS_LLVM_PROFDATA}" "${LEDGER_HARNESS_LLVM_COV}" "${_exclude}"
              ${_cov_bins}
      WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
      COMMENT "Generating coverage report"
      VERBATIM)
  endif()
endfunction()
