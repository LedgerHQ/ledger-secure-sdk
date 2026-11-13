# Locates the Absolution code generator for LedgerHarness.cmake.

# Pinned Absolution release fetched when no local install is provided. Overridable with -D.
set(LEDGER_FUZZ_ABSOLUTION_VERSION "v1.2.0"
    CACHE STRING "Absolution release tag to fetch")

# Fetches the pinned Absolution release by default; set LEDGER_FUZZ_ABSOLUTION_LOCAL_DIR (var or env) to a local install to skip the download.
function(_ledger_harness_resolve_absolution)
  set(_local "${LEDGER_FUZZ_ABSOLUTION_LOCAL_DIR}")
  if(NOT _local AND DEFINED ENV{LEDGER_FUZZ_ABSOLUTION_LOCAL_DIR})
    set(_local "$ENV{LEDGER_FUZZ_ABSOLUTION_LOCAL_DIR}")
  endif()

  if(_local)
    if(NOT EXISTS "${_local}/bin/absolution"
       OR NOT EXISTS "${_local}/lib/cmake/Absolution")
      message(FATAL_ERROR
        "LEDGER_FUZZ_ABSOLUTION_LOCAL_DIR=${_local} is not a valid Absolution "
        "install (expected bin/absolution and lib/cmake/Absolution/).")
    endif()
    set(_root "${_local}")
    message(STATUS "LedgerHarness: using local Absolution at ${_root}")
  else()
    include(FetchContent)
    # Content-pinned, not just tag-pinned: a GitHub release asset can be replaced
    # under an existing tag, so without a hash two configures of the same source
    # tree can silently get different code generators. Update both together.
    # TODO(v1.2.0 release): replace with the sha256 of the release asset.
    set(_absolution_url_hash
        SHA256=0000000000000000000000000000000000000000000000000000000000000000)
    FetchContent_Declare(absolution
      URL https://github.com/Ledger-Donjon/absolution/releases/download/${LEDGER_FUZZ_ABSOLUTION_VERSION}/release-ubuntu-latest-ReleaseFast.zip
      URL_HASH ${_absolution_url_hash}
      DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(absolution)
    set(_root "${absolution_SOURCE_DIR}")
    message(STATUS "LedgerHarness: fetched Absolution ${LEDGER_FUZZ_ABSOLUTION_VERSION} into ${_root}")
  endif()

  set(Absolution_DIR "${_root}/lib/cmake/Absolution"
      CACHE PATH "Absolution CMake package directory" FORCE)
  set(ABSOLUTION_EXECUTABLE "${_root}/bin/absolution"
      CACHE FILEPATH "Absolution code generator binary" FORCE)

  list(APPEND CMAKE_BUILD_RPATH   "${_root}/lib")
  list(APPEND CMAKE_INSTALL_RPATH "${_root}/lib")
  set(CMAKE_BUILD_RPATH   "${CMAKE_BUILD_RPATH}"   PARENT_SCOPE)
  set(CMAKE_INSTALL_RPATH "${CMAKE_INSTALL_RPATH}" PARENT_SCOPE)
endfunction()
