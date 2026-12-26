# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

cmake_minimum_required(VERSION 3.28...4.4)

# In-source builds would drop generated headers (export.h, version.h) right
# next to the real ones in libbacktrace/libbacktrace/. Checked before
# project() so it fails before compiler detection.
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_CURRENT_BINARY_DIR)
  message(FATAL_ERROR "In-source builds are not supported. Remove CMakeCache.txt "
                      "and CMakeFiles/, then configure with -B <dir> or a preset.")
endif()

project(libbacktrace VERSION 1.0.0
  DESCRIPTION "A C library that produces symbolic backtraces"
  LANGUAGES C)

# Tests are on by default only when this package is the top-level project;
# a workspace switches them on explicitly.
if(PROJECT_IS_TOP_LEVEL)
  include(CTest)
endif()
option(LIBBACKTRACE_BUILD_TESTS "Build libbacktrace unit and functional tests" ${PROJECT_IS_TOP_LEVEL})
option(LIBBACKTRACE_REQUIRE_ALL_TESTS "Fail if a tool is missing that unit tests need, instead of leaving them out" OFF)
set(LIBBACKTRACE_OBJECT_TESTFILES_DIR "$ENV{LIBBACKTRACE_OBJECT_TESTFILES_DIR}" CACHE PATH
  "Clone of https://github.com/gimli-rs/object-testfiles, for the tests that read its files")
option(LIBBACKTRACE_BUILD_API_DOCS "Add the target libbacktrace_api_docs (requires Doxygen)" OFF)
option(LIBBACKTRACE_FUZZING "Build the fuzz targets as libFuzzer executables (Clang)" OFF)
if(LIBBACKTRACE_FUZZING AND NOT CMAKE_C_COMPILER_ID MATCHES "Clang")
  message(FATAL_ERROR "LIBBACKTRACE_FUZZING requires Clang (libFuzzer); use the preset fuzz with CC=clang")
endif()

include(GenerateExportHeader)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

# --- Version compatibility ------------------------------------------------------
# Semantic versioning: a new major version may break the API, and so may every
# new minor version while the major version is 0 (CMK-8, CMK-14). The ABI of a
# shared library is not part of the promise (decision 0002).
if(PROJECT_VERSION_MAJOR EQUAL 0)
  set(libbacktrace_soversion 0.${PROJECT_VERSION_MINOR})
  set(libbacktrace_compatibility SameMinorVersion)
else()
  set(libbacktrace_soversion ${PROJECT_VERSION_MAJOR})
  set(libbacktrace_compatibility SameMajorVersion)
endif()

# --- Platform-specific implementation ---------------------------------------------
# The object file format of the target, a directory each (PLAT-1, PLAT-2):
# libbacktrace/<platform>/ defines backtrace_initialize(), declared in
# libbacktrace/private/internal.h (PLAT-3). The directory is added below the
# library target; the configure checks need the choice before.
set(LIBBACKTRACE_PLATFORM "auto" CACHE STRING
  "Object file format: auto, elf, macho, pecoff or unknown (no backtraces)")
set_property(CACHE LIBBACKTRACE_PLATFORM PROPERTY STRINGS auto elf macho pecoff unknown)
if(APPLE)
  set(libbacktrace_detected_platform macho)
elseif(WIN32 OR CYGWIN OR MSYS)
  set(libbacktrace_detected_platform pecoff)
elseif(CMAKE_SYSTEM_NAME STREQUAL "AIX")
  # A Unix system without ELF: its format is XCOFF, which has no reader.
  set(libbacktrace_detected_platform unknown)
elseif(UNIX)
  set(libbacktrace_detected_platform elf)
else()
  set(libbacktrace_detected_platform unknown)
endif()
if(LIBBACKTRACE_PLATFORM STREQUAL "auto")
  set(libbacktrace_platform ${libbacktrace_detected_platform})
  if(libbacktrace_platform STREQUAL "unknown")
    message(WARNING "libbacktrace: unknown object file format, backtraces will not be available")
  endif()
elseif(LIBBACKTRACE_PLATFORM MATCHES "^(elf|macho|pecoff|unknown)$")
  set(libbacktrace_platform ${LIBBACKTRACE_PLATFORM})
else()
  message(FATAL_ERROR "LIBBACKTRACE_PLATFORM must be auto, elf, macho, pecoff or unknown, "
                      "not '${LIBBACKTRACE_PLATFORM}'")
endif()
# Whether the library can read the programs of the target. Where the format
# is not detected, the builder knows better: the choice counts.
set(libbacktrace_platform_is_native OFF)
if(NOT libbacktrace_platform STREQUAL "unknown"
    AND (libbacktrace_platform STREQUAL libbacktrace_detected_platform
      OR libbacktrace_detected_platform STREQUAL "unknown"))
  set(libbacktrace_platform_is_native ON)
endif()

# --- What the target offers -------------------------------------------------------
# The code uses dl_iterate_phdr(), readlink() and others that the headers
# declare only on request when compiler extensions are off (CODE-2).
set(libbacktrace_feature_macros _GNU_SOURCE)
if(APPLE)
  list(APPEND libbacktrace_feature_macros _DARWIN_C_SOURCE)
endif()
include(cmake/libbacktrace-configure-checks.cmake)
configure_file(libbacktrace/private/config.h.in
  ${PROJECT_BINARY_DIR}/libbacktrace/private/config.h @ONLY)
configure_file(libbacktrace/backtrace_supported.h.in
  ${PROJECT_BINARY_DIR}/libbacktrace/backtrace_supported.h @ONLY)
configure_file(libbacktrace/version.h.in ${PROJECT_BINARY_DIR}/libbacktrace/version.h @ONLY)

# --- Library target -----------------------------------------------------------
# libbacktrace.a / libbacktrace.so, imported as backtrace::backtrace.
add_library(libbacktrace)
add_library(backtrace::backtrace ALIAS libbacktrace)
set_target_properties(libbacktrace PROPERTIES
  OUTPUT_NAME            backtrace
  EXPORT_NAME            backtrace
  DEBUG_POSTFIX          d
  VERSION                ${PROJECT_VERSION}
  SOVERSION              ${libbacktrace_soversion}
  C_VISIBILITY_PRESET    hidden)

generate_export_header(libbacktrace
  BASE_NAME        libbacktrace
  EXPORT_FILE_NAME ${PROJECT_BINARY_DIR}/libbacktrace/export.h)

# The sources of every variant of the library; the others depend on the
# target (cmake/libbacktrace-configure-checks.cmake).
set(libbacktrace_common_sources
  libbacktrace/dwarf.c
  libbacktrace/fileline.c
  libbacktrace/posix.c
  libbacktrace/print.c
  libbacktrace/sort.c
  libbacktrace/state.c)

target_sources(libbacktrace
  PRIVATE
    ${libbacktrace_common_sources}
    ${libbacktrace_unwind_sources}
    ${libbacktrace_view_sources}
    ${libbacktrace_alloc_sources}
  PUBLIC FILE_SET HEADERS
    BASE_DIRS ${PROJECT_SOURCE_DIR}
    FILES
      libbacktrace/backtrace.h
  PUBLIC FILE_SET generated TYPE HEADERS
    BASE_DIRS ${PROJECT_BINARY_DIR}
    FILES
      ${PROJECT_BINARY_DIR}/libbacktrace/backtrace_supported.h
      ${PROJECT_BINARY_DIR}/libbacktrace/export.h
      ${PROJECT_BINARY_DIR}/libbacktrace/version.h
  PRIVATE FILE_SET private TYPE HEADERS
    BASE_DIRS ${PROJECT_SOURCE_DIR}
    FILES
      libbacktrace/private/elf_decompress.h
      libbacktrace/private/filenames.h
      libbacktrace/private/internal.h
      libbacktrace/private/platform_config.h)

# Not PUBLIC: the sources need C17, but the public headers only C99, which the
# functional tests check. A program chooses its standard itself (decision 0002).
target_compile_features(libbacktrace PRIVATE c_std_17)
target_compile_definitions(libbacktrace PRIVATE ${libbacktrace_feature_macros})
if(NOT BUILD_SHARED_LIBS)
  target_compile_definitions(libbacktrace PUBLIC LIBBACKTRACE_STATIC_DEFINE)
endif()
# Not a policy but a need of the code: without unwind tables a backtrace
# stops at the first function of the library.
if(LIBBACKTRACE_HAVE_UNWIND_TABLES)
  target_compile_options(libbacktrace PRIVATE -funwind-tables)
endif()

# --- Unit tests -------------------------------------------------------------------
# Static configurations only: hidden visibility keeps internals out of a
# shared library.
get_target_property(libbacktrace_type libbacktrace TYPE)
if(BUILD_TESTING AND LIBBACKTRACE_BUILD_TESTS AND libbacktrace_type STREQUAL "STATIC_LIBRARY")
  set(libbacktrace_unit_tests ON)
else()
  set(libbacktrace_unit_tests OFF)
endif()
if(libbacktrace_unit_tests OR LIBBACKTRACE_FUZZING)
  include(cmake/libbacktrace-test-functions.cmake)
  include(cmake/libbacktrace-fuzz-targets.cmake)
endif()
if(libbacktrace_unit_tests)
  include(cmake/libbacktrace-unit-tests.cmake)
endif()

# --- Platform directory -----------------------------------------------------------
# The one place where a subdirectory of the sources gets its own
# CMakeLists.txt (CMK-11): it is added conditionally. It only contributes
# sources, unit tests and fuzz targets.
add_subdirectory(libbacktrace/${libbacktrace_platform})

# --- API reference ----------------------------------------------------------------
if(LIBBACKTRACE_BUILD_API_DOCS)
  include(cmake/libbacktrace-api-docs.cmake)
endif()

# --- Installation and package export -------------------------------------------
install(TARGETS libbacktrace EXPORT libbacktrace-targets
  FILE_SET HEADERS
  FILE_SET generated)
install(EXPORT libbacktrace-targets
  NAMESPACE   backtrace::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libbacktrace)
configure_package_config_file(cmake/libbacktrace-config.cmake.in
  ${PROJECT_BINARY_DIR}/libbacktrace-config.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libbacktrace)
write_basic_package_version_file(${PROJECT_BINARY_DIR}/libbacktrace-config-version.cmake
  COMPATIBILITY ${libbacktrace_compatibility})
install(FILES
    ${PROJECT_BINARY_DIR}/libbacktrace-config.cmake
    ${PROJECT_BINARY_DIR}/libbacktrace-config-version.cmake
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libbacktrace)
install(FILES LICENSE
  DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/libbacktrace)

# --- Functional tests -------------------------------------------------------------
if(BUILD_TESTING AND LIBBACKTRACE_BUILD_TESTS)
  if(NOT libbacktrace_unit_tests)
    message(STATUS "libbacktrace: shared build, unit tests skipped (functional tests still run)")
  endif()
  add_subdirectory(tests)
endif()
