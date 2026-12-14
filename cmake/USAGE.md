# CMake modules — Usage

This directory hosts the reusable **CMake modules** shipped with the Ledger
Secure SDK. Each module is self-contained and documented in its own section
below. New modules are expected to be added over time; please keep this document
in sync (see [Conventions](#conventions)).

## Modules

| Module             | Entry point      | Purpose                                   |
| ------------------ | ---------------- | ----------------------------------------- |
| [Unit-Test framework](#1-unit-test-framework-ledgerut) | `LedgerUT.cmake` | Unity/CMock unit tests for the SDK and SDK-based apps |
| [App build](#2-app-build-ledgerapp) | `LedgerApp.cmake` | `app` library and device binary of an SDK-based app |
| [Fuzzing and symbolic harness](#3-fuzzing-and-symbolic-harness-ledgerharness) | `LedgerHarness.cmake` | libFuzzer and KLEE targets for SDK-based apps |

---

## 1. Unit-Test framework (`LedgerUT`)

A small framework, based on [Unity](https://github.com/ThrowTheSwitch/Unity) and
[CMock](https://github.com/ThrowTheSwitch/CMock), to write and run unit tests.

It takes care of:

- fetching Unity and CMock (via `FetchContent`, pinned to a fixed commit),
- generating mocks from SDK headers,
- registering tests with CTest,
- producing an LCOV/Cobertura coverage report.

`LedgerUT.cmake` is never included directly: the SDK root `CMakeLists.txt`
includes it when `BUILD_UNIT_TESTS` is on, which the `unit-tests` preset sets.
Two builds use it:

- **SDK unit tests**, configured from the SDK root. Each component declares its
  tests in `<component>/unit-tests/`, built only when the SDK is the top-level
  project.
- **App unit tests**, configured from the app with its `unit-tests` preset.
  `ledger_app()` adds the SDK, calls `ledger_unit_tests_init()` and builds the
  `app` library (see [App build](#2-app-build-ledgerapp)); the SDK tests are
  not built.

### 1.1. Files

| File                       | Role                                                                 |
| -------------------------- | -------------------------------------------------------------------- |
| `LedgerUT.cmake`           | Fetches Unity/CMock and defines the public macros.                   |
| `ut/include_dirs.cmake`    | `UT_INCLUDE_DIRS_SDK`: SDK include paths needed to compile tests.    |
| `ut/compile_defines.cmake` | `UT_COMPILE_DEFS_SDK`: host-only `-D` defines.                       |
| `ut/cmock_config.yml.in`   | CMock configuration template (mock prefix, plugins, strippables).   |
| `ut/gen_coverage.sh`       | Generates `coverage.info` / `coverage.xml` and an HTML report.      |

### 1.2. Requirements

- A C11 host compiler (GCC recommended — coverage uses `gcov`)
- Ruby (CMock's mock generator runs on Ruby — found via `find_program`)
- `lcov` / `genhtml` for coverage, and optionally `lcov_cobertura` for `coverage.xml`

### 1.3. Quick start

SDK unit tests, from the SDK root:

```bash
cmake --preset unit-tests
cmake --build --preset unit-tests
ctest --preset unit-tests
```

App unit tests use the same commands from the app root. The app declares its
tests after `ledger_app()`:

```cmake
ledger_unit_tests_add_test(
    NAME         test_foo
    SOURCES      src/foo.c                       # real sources under test
    MOCK_HEADERS ${LEDGER_SDK_ROOT}/include/os.h # headers to mock (optional)
    INCLUDE_DIRS ${LEDGER_APP_INCLUDE_DIRS} ${UT_INCLUDE_DIRS_SDK}
    COMPILE_DEFS ${UT_COMPILE_DEFS_SDK})
```

### 1.4. Public API

#### `ledger_unit_tests_init()`

Called by the SDK root (SDK unit tests) or by `ledger_app()` (app unit tests).
It:

- enables CTest (`enable_testing()`),
- defaults `CMAKE_BUILD_TYPE` to `Debug`,
- sets C11 and the coverage flags (`--coverage`, `-O0 -g`, `-Wall -pedantic`),
- forbids in-source builds,
- creates the mock output directory and renders `cmock_config.yml` from the
  template (`LEDGER_UT_CMOCK_CONFIG`, see [1.7](#17-cmock-configuration)),
- adds the global `TEST` define and silences `PRINTF(...)`,
- creates the `generate_coverage` target, for the files under the project root.

#### `ledger_unit_tests_add_test(NAME … SOURCES … MOCK_HEADERS … INCLUDE_DIRS … COMPILE_DEFS … COMPILE_OPTIONS … LINK_OPTIONS …)`

Declares one Unity/CMock test executable and registers it with CTest. The test
gets the target and feature defines from `ledger::target-profile`.

| Argument          | Required | Meaning                                                          |
| ----------------- | -------- | ---------------------------------------------------------------- |
| `NAME`            | yes      | Test name. The test entry file must be `<NAME>.c`.               |
| `SOURCES`         | no       | Real source files under test (compiled into this test).          |
| `MOCK_HEADERS`    | no       | Headers from which CMock generates `Mock<name>.c` stubs.         |
| `INCLUDE_DIRS`    | no       | Extra include directories (added *before* the defaults).         |
| `COMPILE_DEFS`    | no       | Extra preprocessor defines.                                      |
| `COMPILE_OPTIONS` | no       | Extra compiler flags.                                            |
| `LINK_OPTIONS`    | no       | Extra linker flags.                                              |
| `NO_TARGET_PROFILE` | no     | Skip `ledger::target-profile` and the generated glyphs, for a test of another device. |

Every test executable is built with AddressSanitizer and UndefinedBehaviorSanitizer
(`-fsanitize=address,undefined -fno-sanitize-recover=undefined`): an invalid memory
access or an undefined behaviour aborts the test with its location and call stack.
Configure with `-DLEDGER_UT_SANITIZERS=OFF` to build without them.

Each test is stopped and reported as failed after `LEDGER_UT_TEST_TIMEOUT` seconds
(60 by default): configure with `-DLEDGER_UT_TEST_TIMEOUT=<seconds>` to change it.

Mocks are generated at most once per header, even if several tests mock it
(deduplicated via the `CMOCK_MOCKED_HEADERS` global property). With GCC, the
generated `Mock*.c` files are compiled with `-Wno-nonnull-compare`, since CMock
compares to NULL the arguments that SDK headers declare `nonnull`.

#### Exceptions (`TRY` / `CATCH` / `THROW`)

`LEDGER_UT_EXCEPTION_STUBS` is a source file implementing `try_context_get()`,
`try_context_set()` and `os_longjmp()` on the host, as the device does: a `THROW` jumps to
the innermost `TRY`, and a `THROW` outside of any `TRY` fails the test. Add it to the
`SOURCES` of the tests running code that can throw:

```cmake
ledger_unit_tests_add_test(
    NAME    test_foo
    SOURCES ../../src/foo.c ${LEDGER_UT_EXCEPTION_STUBS})
```

Its functions are weak symbols: a test can still define its own versions.

### 1.5. Coverage

`ledger_unit_tests_init()` creates a `generate_coverage` target. After building and running
the tests:

```bash
cmake --build --preset unit-tests --target generate_coverage
```

`gen_coverage.sh` captures gcov data, keeps the project sources, drops the build
directory (mocks, `_deps/`) and the `unit-tests/` directories, and emits:

- `coverage.info`  — LCOV tracefile
- `coverage/`      — HTML report (`genhtml`)
- `coverage.xml`   — Cobertura report for CI (only if `lcov_cobertura` is installed)

The script auto-detects whether it runs against the `app` library
(`CMakeFiles/app.dir`) or plain SDK tests and scopes the report accordingly.

### 1.6. Target and features

Tests are built for the target and features of the `unit-tests` preset, through
`ledger::target-profile`, the same profile as the device build. Change them in
the preset, or with `ledger_app()` `FEATURES` / `DISABLE` for an app.

### 1.7. CMock configuration

The default template `cmock_config.yml.in` enables the `ignore`, `expect_any_args` and
`callback` plugins. To use another configuration, for instance to enable `return_thru_ptr`,
set `LEDGER_UT_CMOCK_CONFIG` to your own template before `ledger_app()`:

```cmake
set(LEDGER_UT_CMOCK_CONFIG ${CMAKE_CURRENT_SOURCE_DIR}/cmock_config.yml.in)
```

The template is rendered with `configure_file(... @ONLY)`: keep `:mock_path: '@CMOCK_GEN_DIR@'`
and the `:strippables:` of the default template, which SDK headers need to be mocked.

## 2. App build (`LedgerApp`)

Included by the app, which then calls `ledger_app()`; `ledger_app()` adds the SDK.

### 2.1. App files

The app `CMakePresets.json` only includes the SDK presets, which declare one preset per
device (`nanox`, `nanos2`, `stax`, `flex`, `apex_p`, `apex_m`, `apollo`) and `unit-tests`:

```json
{
  "version": 7,
  "include": ["$penv{BOLOS_SDK}/cmake/presets/LedgerAppPresets.json"]
}
```

The app `CMakeLists.txt` starts with:

```cmake
cmake_minimum_required(VERSION ${LEDGER_CMAKE_MINIMUM_VERSION})
project(my-app VERSION 1.0.0 LANGUAGES C)
include($ENV{BOLOS_SDK}/cmake/LedgerApp.cmake)
```

`LEDGER_CMAKE_MINIMUM_VERSION` comes from the SDK presets, so raising the CMake minimum
version is done in the SDK only.

The version comes from the app `project(... VERSION x.y.z)`, followed by the optional
`ledger_app()` `VERSION_SUFFIX`, and gives `APPVERSION`, `MAJOR_VERSION`, `MINOR_VERSION`
and `PATCH_VERSION`. A version containing a `-` (e.g. `1.0.0-dev`) also defines `DEV_VERSION` and
`GIT_COMMIT`, the app `HEAD` short commit hash.

### 2.2. `ledger_app()`

```cmake
ledger_app(
    NAME            "MyApp"
    AUTHOR          "My Company"          # optional
    COPYRIGHT       "My Company"          # optional
    VERSION_SUFFIX  "-dev"                # optional
    VARIANT_PARAM   COIN
    VARIANTS        MYCOIN
    ICON_NANOX      icons/app_14px.gif
    ICON_NANOS2     icons/app_14px.gif
    ICON_STAX       icons/app_32px.gif
    ICON_FLEX       icons/app_40px.gif
    ICON_APEX_P     icons/app_32px_apex.png
    GLYPHS_DIR      glyphs                # optional
    FEATURES        BLUETOOTH NBGL_QRCODE # optional
    DISABLE         STANDARD_U2F          # optional
    EXCLUDE_SOURCES src/unused.c          # optional
    EXTRA_SOURCES   $ENV{BOLOS_SDK}/lib/x.c  # optional
    CURVES          secp256k1
    PATHS           "44'/1'"
    PATHS_SLIP21    "LEDGER-MyApp"        # optional
)
```

| Argument          | Meaning                                                              |
| ----------------- | -------------------------------------------------------------------- |
| `NAME`            | Application name (`APPNAME`), required                               |
| `AUTHOR`          | Author (`APP_METADATA_AUTHOR`); `"unknown"` with a warning when missing |
| `COPYRIGHT`       | Copyright holder; `APP_METADATA_COPYRIGHT` is `"(c) <year> <holder>"`; `"unknown"` with a warning when missing |
| `VERSION_SUFFIX`  | Appended as is to the `project()` version in `APPVERSION`; starts with `-` or `+` (`"-dev"`, `"-rc1"`) |
| `VARIANT_PARAM`   | Name of the variant cache variable, required, see [2.3](#23-variants) |
| `VARIANTS`        | Variants of the app, the first one being the default, required       |
| `ICON_<TARGET>`   | App icon, required for the target being built                        |
| `GLYPHS_DIR`      | App glyphs directory                                                 |
| `ICON_HOME_NANO`  | Nano home screen icon, generated from the Nano app icon; its file name gives the glyph name |
| `FEATURES`        | Sets `ENABLE_<feature>`, see `sdk/target_profile.cmake`              |
| `DISABLE`         | Sets `DISABLE_<feature>`, see `sdk/target_profile.cmake` and `sdk/compile_options.cmake` |
| `PERMISSIONS`     | Sets `HAVE_APPLICATION_FLAG_<permission>`, see `include/appflags.h`  |
| `CUSTOM_APP_FLAGS`| Extra application flags, added to the computed ones                  |
| `APP_STORAGE_SIZE`| Application storage size in bytes, with `FEATURES APP_STORAGE`       |
| `EXCLUDE_SOURCES` | Sources left out of `app`                                            |
| `EXTRA_SOURCES`   | Sources outside `src/` added to `app`, absolute or relative to the app root |
| `INCLUDE_DIRS`    | Extra include directories                                            |
| `CURVES`          | Derivation curves, required for a device build                       |
| `PATHS`           | Derivation paths, none by default                                    |
| `PATHS_SLIP21`    | SLIP-21 derivation labels, none by default; adds the slip21 curve   |
| `DEPENDENCIES`    | Applications this one depends on, as `<name>[:<version>]`            |

The copyright year is the year of the app `HEAD` commit, or of `SOURCE_DATE_EPOCH` when set,
so that rebuilding a commit gives the same binary; outside a git repository, `SOURCE_DATE_EPOCH`
is required. It is computed at configure time: re-configure after a commit changing the year.

Paths are relative to the app root. A `PERMISSIONS`, `FEATURES` or `DISABLE` name with
no matching SDK option fails the configure step.
App defines are given to the `app` target after `ledger_app()`:

```cmake
target_compile_definitions(app PRIVATE APP_TICKER="ABC")
```
The stack protector and LTO are on unless disabled with `DISABLE STACK_PROTECTOR`
or `DISABLE LINK_TIME_OPTIMIZATION`.

The application storage is enabled with `FEATURES APP_STORAGE`, plus
`APP_STORAGE_PROP_SETTINGS` and / or `APP_STORAGE_PROP_DATA`. Its size is
`APP_STORAGE_SIZE` (480 bytes by default):

```cmake
ledger_app(
    ...
    APP_STORAGE_SIZE 256
    FEATURES APP_STORAGE APP_STORAGE_PROP_SETTINGS
)
```

The application flags are computed as in `Makefile.standard_app`, from `PERMISSIONS`,
`CUSTOM_APP_FLAGS` and the features (BLE or NFC give `BOLOS_SETTINGS`,
`SWAP` gives `LIBRARY`).

`ledger_app()` adds the SDK, then creates the `app` static library from every `src/**/*.c` of the app, minus
`EXCLUDE_SOURCES` (paths relative to the app root), plus `EXTRA_SOURCES`. Every `src/` directory
holding a header is an include directory, listed in `LEDGER_APP_INCLUDE_DIRS`
afterwards; `INCLUDE_DIRS` (optional) adds others. Adding a source or header
file re-runs the configure step. For a device build, it also creates
`bin/app.elf`, `bin/app.hex`, `bin/app.apdu`, `app.map` (linker map) and `app.asm`. For a unit-test build, it calls
`ledger_unit_tests_init()` and leaves out `main.c` / `app_main.c`.

As `make load` and `make delete`, a device build installs or removes the app on a
connected device:

```bash
cmake --build --preset flex --target load
cmake --build --preset flex --target delete
```

As `make scan-build`, a device build can be analyzed with the Clang Static Analyzer. The target
rebuilds the app in `scan/build` of the build directory with the same options, and writes the report to
`scan/output-scan`; `SCAN_BUILD` selects another driver. It fails when bugs are found:

```bash
cmake --build --preset flex --target scan-build
```

As `make list-defines`, the `list-defines` target prints every define of the app sources.
The configure step also writes them to `app_defines.txt` in the build directory, one per line.

### 2.3. Variants

`VARIANT_PARAM` names a cache variable holding the variant being built, one of `VARIANTS`,
the first one by default. It is set at configure time, as the make variable of the same name:

```bash
cmake --preset flex -DCOIN=MYCOIN_TESTNET
```

`listvariants` prints the variants, as `make listvariants`. `ledger_app()` only checks the
value: what changes from one variant to another is up to the app. To use the variant in the
arguments of `ledger_app()`, declare the cache variable first, with the same default:

```cmake
set(COIN MYCOIN CACHE STRING "Coin the app is built for")
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/coins/${COIN}.cmake)  # sets APPNAME, COIN_PATH, ...

ledger_app(
    NAME          "${APPNAME}"
    VARIANT_PARAM COIN
    VARIANTS      MYCOIN MYCOIN_TESTNET
    PATHS         ${COIN_PATH}
    ...
)
```

### 2.4. Build options

The make variables are CMake options of the same name and effect, set at configure time:

```bash
cmake --preset flex -DDEBUG=1
```

| Option                        | Effect                                                                   |
| ----------------------------- | ------------------------------------------------------------------------ |
| `DEBUG`                       | `-Og -g3` instead of `-Oz -g0`, `PRINTF` over the debug channel          |
| `DEBUG_OVER_USB`              | `PRINTF` over USB CDC, without the OS IO stack; not with `DEBUG`         |
| `DEBUG_SEMIHOSTED`            | `PRINTF` to the Speculos console through semihosting; not with `DEBUG_OVER_USB` |
| `DISABLE_DEBUG_LEDGER_ASSERT` | No assert display in a `DEBUG` / `DEBUG_OVER_USB` build                  |
| `DISABLE_DEBUG_THROW`         | No `THROW` tracing in a `DEBUG` / `DEBUG_OVER_USB` build                 |
| `DEBUG_OS_STACK_CONSUMPTION`  | Tracks the OS stack consumption                                          |
| `MEMORY_PROFILING`            | Traces the dynamic allocator (`HAVE_MEMORY_PROFILING`), with `DEBUG` only |
| `ENABLE_SDK_WERROR`           | SDK warnings become errors                                               |

`DEBUG` drives the optimization level, not `CMAKE_BUILD_TYPE`: as with make, the
`-O` / `-g` flags are on the compile line only, so the LTO code generation at link
time is the same.

---

## 3. Fuzzing and symbolic harness (`LedgerHarness`)

Builds [libFuzzer](https://llvm.org/docs/LibFuzzer.html) targets, and optionally
[KLEE](https://klee-se.org/) symbolic targets, for embedded apps built on top of
the SDK. [Absolution](https://github.com/Ledger-Donjon/absolution) generates the
model of the app's global state; an app describes its targets and commands in a
`fuzz-manifest.toml`.

It takes care of:

- fetching Absolution (pinned release) and adding the SDK fuzz libraries
  (mocks, instrumented SDK sources),
- generating command tables, dictionaries and a seed corpus from the manifest,
- compiling fuzzers with the SDK defines and the sanitizers,
- registering seed replays and self-tests with CTest,
- producing an LCOV/Cobertura coverage report, like `LedgerUT`.

The fuzz framework itself (manifest, harness, mocks, campaigns) is documented
in `fuzzing/doc/` (Doxygen).

### 3.1. Files

| File                                | Role                                                                     |
| ----------------------------------- | ------------------------------------------------------------------------ |
| `LedgerHarness.cmake`               | Entry point. Defines the options and the public functions.               |
| `harness/absolution.cmake`          | Absolution release pin and resolution (download or local install).       |
| `harness/wraps.cmake`               | `LEDGER_FUZZ_WRAPS`: SDK symbols the mocks replace with `-Wl,--wrap`.     |
| `harness/EmitPrefixSize.cmake`      | Build-time script compiling Absolution's state-prefix size into a fuzzer. |
| `harness/gen_coverage.sh`           | Turns the LLVM profiles into `coverage.info` / `coverage.xml` and HTML.  |
| `presets/LedgerHarnessPresets.json` | `fuzz` and `fuzz-sym` configure, build and test presets.                 |

### 3.2. Requirements

- CMake >= 3.28 with the presets (3.20 without), Ninja
- clang with libFuzzer, and `ld.lld` (fuzzers link with `-fuse-ld=lld`)
- `llvm-profdata` / `llvm-cov` of the compiler's major version, for coverage
- Python >= 3.11 (manifest, seed and self-test scripts)
- Optionally `lcov_cobertura` for `coverage.xml`, and KLEE with its matching
  clang/llvm for `fuzz-sym`

### 3.3. Quick start

Create a `CMakeLists.txt` for your app's fuzzers (e.g. in `tests/fuzzing/`):

```cmake
cmake_minimum_required(VERSION 3.20)
project(my_app_fuzzers LANGUAGES C)

# App root: its defines are read from there.
get_filename_component(APP_BUILD_PATH ${CMAKE_CURRENT_SOURCE_DIR}/../.. ABSOLUTE)

include(${BOLOS_SDK}/cmake/LedgerHarness.cmake)
ledger_harness_init()

file(GLOB_RECURSE APP_SOURCES CONFIGURE_DEPENDS
    ${APP_BUILD_PATH}/src/*.c
    ${CMAKE_CURRENT_SOURCE_DIR}/mock/*.c)
list(REMOVE_ITEM APP_SOURCES ${APP_BUILD_PATH}/src/main.c)  # libFuzzer owns main()
ledger_harness_collect_include_dirs(APP_INCLUDE_DIRS ${APP_BUILD_PATH}/src)

ledger_harness_add_app(
    MANIFEST            ${CMAKE_CURRENT_SOURCE_DIR}/fuzz-manifest.toml
    SOURCES             ${APP_SOURCES}
    INCLUDE_DIRECTORIES ${APP_INCLUDE_DIRS} ${CMAKE_CURRENT_SOURCE_DIR}/mock
    COMPILE_DEFINITIONS FUZZING_BUILD_MODE_UNSAFE_FOR_PRODUCTION=1)
```

and a `CMakePresets.json` next to it:

```json
{
  "version": 7,
  "include": ["$penv{BOLOS_SDK}/cmake/presets/LedgerHarnessPresets.json"]
}
```

Then configure, build, run and report:

```bash
export BOLOS_SDK=/path/to/ledger-secure-sdk
cmake --preset fuzz
cmake --build --preset fuzz
ctest --preset fuzz
cmake --build --preset fuzz --target generate_coverage
```

The fuzzers land in `build/fuzz/`; `./build/fuzz/fuzz_app corpus/` starts a
campaign. Without presets: `cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=clang
-DBOLOS_SDK=$BOLOS_SDK`.

`BUILD_FUZZERS` plays the role of `BUILD_UNIT_TESTS`: `ledger_harness_add_app()`
does nothing when it is `OFF`.

### 3.4. Public API

#### `ledger_harness_init()`

Call once after `project()`. It:

- enables CTest (`enable_testing()`),
- defaults `CMAKE_BUILD_TYPE` to `RelWithDebInfo`,
- resolves Absolution (pinned release, or `LEDGER_FUZZ_ABSOLUTION_LOCAL_DIR`),
- adds the SDK fuzz libraries as the `secure_sdk` target, with the app's
  defines: those of the `list-defines` target for an app calling `ledger_app()`, configured
  for `TARGET` without its device toolchain and with `APP_CONFIGURE_ARGS`, else
  `make list-defines` in `APP_BUILD_PATH`.

#### `ledger_harness_add_app(MANIFEST … SOURCES … INCLUDE_DIRECTORIES … COMPILE_DEFINITIONS …)`

Builds every target of the manifest and registers it with CTest.

| Argument              | Required | Meaning                                                        |
| --------------------- | -------- | -------------------------------------------------------------- |
| `MANIFEST`            | no       | Fuzz manifest. Defaults to `fuzz-manifest.toml` next to the caller. |
| `SOURCES`             | yes      | App and mock sources; Absolution models their globals.         |
| `INCLUDE_DIRECTORIES` | no       | Include directories.                                           |
| `COMPILE_DEFINITIONS` | no       | App-specific defines (SDK defines come with `secure_sdk`).     |

For each manifest target `<t>` it creates:

- `<t>`: the fuzzer. Targets whose manifest has `[[commands]]` run a session of
  APDUs per input on the SDK harness;
- `<t>_hostmem`: the same with `lib_alloc` on host `malloc`, so ASan sees each
  chunk (session targets, `LEDGER_FUZZ_HOSTMEM`);
- `<t>_seeds`: the seed corpus, in `_ledger_harness/<t>/seeds/` under the build dir;
- `sym_<t>` and `sym_<t>_klee`: the KLEE bitcode and its run (`LEDGER_SYM`,
  targets with `symbolic = true`).

#### `ledger_harness_add_fuzz_target(NAME … SOURCES … [HARNESS …] [SEQUENCE] [HOSTMEM])`

One fuzzer without a manifest: a wrapper over Absolution's
`absolution_add_fuzzer()` that links `secure_sdk` and applies the SDK wraps and
zero lists. `ledger_harness_add_sym_target()` is its KLEE counterpart.

#### Helpers

- `ledger_harness_collect_include_dirs(<out> <root>...)`: every directory
  holding a header under the roots.
- `ledger_harness_bootstrap_file(<path> <content>)`: writes a file if missing.
- `ledger_harness_harden_fuzz_target(<target>)` /
  `ledger_harness_harden_sym_target(<target>)`: the SDK wraps for targets made
  with Absolution's functions directly, as `fuzzing/sdk-fuzz/` does.

### 3.5. Tests and coverage

For each target, `ledger_harness_add_app()` registers:

- `<t>_seeds` (and `<t>_hostmem_seeds`): replays the seed corpus once; a crash
  or sanitizer report fails it,
- `<t>_selftest` (session targets, or targets with `must_reach`):
  `fuzzing/scripts/selftest.py` checks that every seed command reaches its
  handler (no `6D00` / `6E00`) and that the `must_reach` functions are covered.

With `FUZZ_ENABLE_SOURCE_COVERAGE` (default `ON`), the replays write LLVM
profiles to `profraw/` in the build dir, and `generate_coverage` turns them into
the same artifacts as the unit tests:

- `coverage.info`: LCOV tracefile
- `coverage/`: HTML report
- `coverage.xml`: Cobertura report for CI (only if `lcov_cobertura` is installed)

Only app sources are reported: the SDK, the build dir, the fuzz harness and the
manifest's `[coverage].exclude_regexes` are left out.

### 3.6. Configuration

| Preset     | Configuration                                                                    |
| ---------- | -------------------------------------------------------------------------------- |
| `fuzz`     | clang, Ninja, `RelWithDebInfo`, ASan + UBSan, coverage, `flex`, in `build/fuzz/` |
| `fuzz-sym` | `fuzz` plus `LEDGER_SYM=ON`; reads `LEDGER_SYM_TOOLCHAIN_BIN` from the environment |

| Variable                           | Default                  | Meaning                                                  |
| ---------------------------------- | ------------------------ | -------------------------------------------------------- |
| `BUILD_FUZZERS`                    | `ON`                     | Build the targets of `ledger_harness_add_app()`          |
| `APP_BUILD_PATH`                   | parent of the caller     | App root, where the app defines are read                 |
| `APP_CONFIGURE_ARGS`               | empty                    | `-D` arguments of the app configure step giving the defines of an app calling `ledger_app()`, e.g. `-DCOIN=MYCOIN_TESTNET` |
| `TARGET`                           | `$BOLOS_SDK/.target`     | `flex` or `stax`                                         |
| `SANITIZER`                        | `address`                | `address` (with UBSan), `memory` or `undefined`          |
| `FUZZ_ENABLE_SOURCE_COVERAGE`      | `ON`                     | LLVM source coverage, for `generate_coverage`            |
| `LEDGER_FUZZ_HOSTMEM`              | `ON`                     | Also build `<t>_hostmem`                                 |
| `LEDGER_FUZZ_APP_UBSAN_IGNORELIST` | unset                    | App UBSan ignorelist; set before `ledger_harness_init()` |
| `LEDGER_FUZZ_ABSOLUTION_VERSION`   | pinned release           | Absolution release to fetch                              |
| `LEDGER_FUZZ_ABSOLUTION_LOCAL_DIR` | unset                    | Local Absolution install (variable or environment)       |
| `LEDGER_SYM`                       | `OFF`                    | Also build `sym_<t>` for `symbolic = true` targets       |
| `LEDGER_SYM_TOOLCHAIN_BIN`         | unset                    | clang/llvm bin dir matching KLEE (LLVM 13 for KLEE 3.x)  |
| `LEDGER_SYM_KLEE_COMMAND`          | `klee`                   | KLEE launcher, e.g. `snap run klee`                      |
| `LEDGER_SYM_MAX_TIME`              | `300`                    | KLEE `--max-time` of `sym_<t>_klee`, in seconds          |
| `LEDGER_SYM_KLEE_ARGS`             | unset                    | KLEE flags replacing `LEDGER_SYM_KLEE_DEFAULT_ARGS`      |
| `LEDGER_SYM_SEED_DIR`              | unset                    | KLEE seeds, `<dir>/<t>/*.ktest`, passed as `--seed-dir`  |
| `LEDGER_SYM_SEED_TIME`             | unset                    | KLEE `--seed-time` in seconds; unset: every seed runs    |
| `LEDGER_SYM_SEED_MASKS`            | `OFF`                    | Seeded sequence targets: only the bytes each seed's `fuzz_sym_mask` names are symbolic |
| `LEDGER_SYM_JOBS`                  | `1`                      | Seeded runs: KLEE processes side by side, job k on `<dir>/<t>/<k>`, each with 8000 MB / jobs of `--max-memory` |
| `LEDGER_SYM_SEED_SLICE`            | `0`                      | Seeded runs: seconds each seed runs alone in its own KLEE process, one after another in its job; `0`: a job runs its seeds side by side (`sym-campaign.sh` passes `60` with taint aims) |

### 3.7. Migrating from `LedgerAppFuzz.cmake`

`fuzzing/cmake/LedgerAppFuzz.cmake` is deprecated and will be removed in the
next SDK release. Until then it still builds unmigrated apps, and
`fuzzing/scripts/cfl-build.sh` keeps their committed `invariants/*.zon` flow.
The local scripts (`app-campaign.sh`, `replay-coverage.sh`) only support
`LedgerHarness`. To migrate:

- replace `include(.../LedgerAppFuzz.cmake)`, `ledger_fuzz_setup()` and
  `ledger_fuzz_add_app_target()` with `include(${BOLOS_SDK}/cmake/LedgerHarness.cmake)`,
  `ledger_harness_init()` and `ledger_harness_add_app()`,
- delete the committed `invariants/*.zon` and gitignore them: Absolution
  builds the model during the compile,
- keep `invariants/zero-symbols.txt` and `invariants/domain-overrides.txt`,
  minus the overrides of `fuzz_mock_nbgl_reject`, `fuzz_mock_crypto_fail` and
  `fuzz_mock_pki_fail` (`fuzz_env` replaces them).

---

## Conventions

Guidelines for adding a new module to this directory:

- **One module = one entry point** (`<Name>.cmake`), the only kind of file at the
  top level of `cmake/`, included by consumers via
  `include($ENV{BOLOS_SDK}/cmake/<Name>.cmake)`.
- Everything else goes in a subdirectory: `sdk/` for the SDK build itself, `app/`,
  `ut/` and `harness/` for the internals of `LedgerApp`, `LedgerUT` and
  `LedgerHarness`, plus `presets/` and `toolchains/`.
- Prefix public macros/functions with the module name (e.g. `ledger_unit_tests_*`)
  to avoid clashing in the caller's scope.
- Document the module by adding a new top-level section here and a row in the
  [Modules](#modules) table.
