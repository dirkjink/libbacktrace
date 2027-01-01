# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

cmake_minimum_required(VERSION 3.28...4.4)

# In-source builds would drop generated headers (export.h, version.h) right
# next to the real ones in libstacktrail/libstacktrail/. Checked before
# project() so it fails before compiler detection.
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_CURRENT_BINARY_DIR)
  message(FATAL_ERROR "In-source builds are not supported. Remove CMakeCache.txt "
                      "and CMakeFiles/, then configure with -B <dir> or a preset.")
endif()

project(libstacktrail VERSION 1.1.0
  DESCRIPTION "A C library that produces symbolic backtraces"
  LANGUAGES C)

# Tests are on by default only when this package is the top-level project;
# a workspace switches them on explicitly.
if(PROJECT_IS_TOP_LEVEL)
  include(CTest)
endif()
option(LIBSTACKTRAIL_BUILD_TESTS "Build libstacktrail unit and functional tests" ${PROJECT_IS_TOP_LEVEL})
option(LIBSTACKTRAIL_REQUIRE_ALL_TESTS "Fail if a tool is missing that unit tests need, instead of leaving them out" OFF)
set(LIBSTACKTRAIL_OBJECT_TESTFILES_DIR "$ENV{LIBSTACKTRAIL_OBJECT_TESTFILES_DIR}" CACHE PATH
  "Clone of https://github.com/gimli-rs/object-testfiles, for the tests that read its files")
option(LIBSTACKTRAIL_BUILD_API_DOCS "Add the target libstacktrail_api_docs (requires Doxygen)" OFF)
option(LIBSTACKTRAIL_FUZZING "Build the fuzz targets as libFuzzer executables (Clang)" OFF)
if(LIBSTACKTRAIL_FUZZING AND NOT CMAKE_C_COMPILER_ID MATCHES "Clang")
  message(FATAL_ERROR "LIBSTACKTRAIL_FUZZING requires Clang (libFuzzer); use the preset fuzz with CC=clang")
endif()

include(GenerateExportHeader)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

# --- Version compatibility ------------------------------------------------------
# Semantic versioning: a new major version may break the API, and so may every
# new minor version while the major version is 0 (CMK-8, CMK-14). The ABI of a
# shared library is not part of the promise (decision 0002).
if(PROJECT_VERSION_MAJOR EQUAL 0)
  set(libstacktrail_soversion 0.${PROJECT_VERSION_MINOR})
  set(libstacktrail_compatibility SameMinorVersion)
else()
  set(libstacktrail_soversion ${PROJECT_VERSION_MAJOR})
  set(libstacktrail_compatibility SameMajorVersion)
endif()

# --- Platform-specific implementation ---------------------------------------------
# The object file format of the target, a directory each (PLAT-1, PLAT-2):
# libstacktrail/<platform>/ defines stacktrail_initialize(), declared in
# libstacktrail/private/internal.h (PLAT-3). The directory is added below the
# library target; the configure checks need the choice before.
set(LIBSTACKTRAIL_PLATFORM "auto" CACHE STRING
  "Object file format: auto, elf, macho, pecoff or unknown (no backtraces)")
set_property(CACHE LIBSTACKTRAIL_PLATFORM PROPERTY STRINGS auto elf macho pecoff unknown)
if(APPLE)
  set(libstacktrail_detected_platform macho)
elseif(WIN32 OR CYGWIN OR MSYS)
  set(libstacktrail_detected_platform pecoff)
elseif(CMAKE_SYSTEM_NAME STREQUAL "AIX")
  # A Unix system without ELF: its format is XCOFF, which has no reader.
  set(libstacktrail_detected_platform unknown)
elseif(UNIX)
  set(libstacktrail_detected_platform elf)
else()
  set(libstacktrail_detected_platform unknown)
endif()
if(LIBSTACKTRAIL_PLATFORM STREQUAL "auto")
  set(libstacktrail_platform ${libstacktrail_detected_platform})
  if(libstacktrail_platform STREQUAL "unknown")
    message(WARNING "libstacktrail: unknown object file format, backtraces will not be available")
  endif()
elseif(LIBSTACKTRAIL_PLATFORM MATCHES "^(elf|macho|pecoff|unknown)$")
  set(libstacktrail_platform ${LIBSTACKTRAIL_PLATFORM})
else()
  message(FATAL_ERROR "LIBSTACKTRAIL_PLATFORM must be auto, elf, macho, pecoff or unknown, "
                      "not '${LIBSTACKTRAIL_PLATFORM}'")
endif()
# Whether the library can read the programs of the target. Where the format
# is not detected, the builder knows better: the choice counts.
set(libstacktrail_platform_is_native OFF)
if(NOT libstacktrail_platform STREQUAL "unknown"
    AND (libstacktrail_platform STREQUAL libstacktrail_detected_platform
      OR libstacktrail_detected_platform STREQUAL "unknown"))
  set(libstacktrail_platform_is_native ON)
endif()

# --- What the target offers -------------------------------------------------------
# The code uses dl_iterate_phdr(), readlink() and others that the headers
# declare only on request when compiler extensions are off (CODE-2).
set(libstacktrail_feature_macros _GNU_SOURCE)
if(APPLE)
  list(APPEND libstacktrail_feature_macros _DARWIN_C_SOURCE)
endif()
include(cmake/libstacktrail-configure-checks.cmake)
configure_file(libstacktrail/private/config.h.in
  ${PROJECT_BINARY_DIR}/libstacktrail/private/config.h @ONLY)
configure_file(libstacktrail/stacktrail_supported.h.in
  ${PROJECT_BINARY_DIR}/libstacktrail/stacktrail_supported.h @ONLY)
configure_file(libstacktrail/version.h.in ${PROJECT_BINARY_DIR}/libstacktrail/version.h @ONLY)

# --- Library target -----------------------------------------------------------
# libstacktrail.a / libstacktrail.so, imported as stacktrail::stacktrail.
add_library(libstacktrail)
add_library(stacktrail::stacktrail ALIAS libstacktrail)
set_target_properties(libstacktrail PROPERTIES
  OUTPUT_NAME            stacktrail
  EXPORT_NAME            stacktrail
  DEBUG_POSTFIX          d
  VERSION                ${PROJECT_VERSION}
  SOVERSION              ${libstacktrail_soversion}
  C_VISIBILITY_PRESET    hidden
  LIBSTACKTRAIL_HAS_UNWINDER "${LIBSTACKTRAIL_HAVE_UNWIND}")
target_link_libraries(libstacktrail PRIVATE ${libstacktrail_unwind_libraries})
# Installed as shared libraries, libunwindtrail lies beside this one. Windows
# looks there by itself.
if(HAVE_UNWINDTRAIL)
  if(APPLE)
    set_target_properties(libstacktrail PROPERTIES INSTALL_RPATH "@loader_path")
  elseif(UNIX)
    set_target_properties(libstacktrail PROPERTIES INSTALL_RPATH "$ORIGIN")
  endif()
endif()

generate_export_header(libstacktrail
  BASE_NAME        libstacktrail
  EXPORT_FILE_NAME ${PROJECT_BINARY_DIR}/libstacktrail/export.h)

# The sources of every variant of the library; the others depend on the
# target (cmake/libstacktrail-configure-checks.cmake).
set(libstacktrail_common_sources
  libstacktrail/dwarf.c
  libstacktrail/fileline.c
  libstacktrail/module.c
  libstacktrail/posix.c
  libstacktrail/print.c
  libstacktrail/sort.c
  libstacktrail/state.c)

target_sources(libstacktrail
  PRIVATE
    ${libstacktrail_common_sources}
    ${libstacktrail_unwind_sources}
    ${libstacktrail_view_sources}
    ${libstacktrail_alloc_sources}
  PUBLIC FILE_SET HEADERS
    BASE_DIRS ${PROJECT_SOURCE_DIR}
    FILES
      libstacktrail/stacktrail.h
  PUBLIC FILE_SET generated TYPE HEADERS
    BASE_DIRS ${PROJECT_BINARY_DIR}
    FILES
      ${PROJECT_BINARY_DIR}/libstacktrail/stacktrail_supported.h
      ${PROJECT_BINARY_DIR}/libstacktrail/export.h
      ${PROJECT_BINARY_DIR}/libstacktrail/version.h
  PRIVATE FILE_SET private TYPE HEADERS
    BASE_DIRS ${PROJECT_SOURCE_DIR}
    FILES
      libstacktrail/private/elf_decompress.h
      libstacktrail/private/filenames.h
      libstacktrail/private/internal.h
      libstacktrail/private/platform_config.h
      libstacktrail/private/unwinder.h)

# Not PUBLIC: the sources need C17, but the public headers only C99, which the
# functional tests check. A program chooses its standard itself (decision 0002).
target_compile_features(libstacktrail PRIVATE c_std_17)
target_compile_definitions(libstacktrail PRIVATE ${libstacktrail_feature_macros})
if(NOT BUILD_SHARED_LIBS)
  target_compile_definitions(libstacktrail PUBLIC LIBSTACKTRAIL_STATIC_DEFINE)
endif()
# Not a policy but a need of the code: without unwind tables a backtrace
# stops at the first function of the library.
if(LIBSTACKTRAIL_HAVE_UNWIND_TABLES)
  target_compile_options(libstacktrail PRIVATE -funwind-tables)
endif()

# --- Unit tests -------------------------------------------------------------------
# Static configurations only: hidden visibility keeps internals out of a
# shared library.
get_target_property(libstacktrail_type libstacktrail TYPE)
if(BUILD_TESTING AND LIBSTACKTRAIL_BUILD_TESTS AND libstacktrail_type STREQUAL "STATIC_LIBRARY")
  set(libstacktrail_unit_tests ON)
else()
  set(libstacktrail_unit_tests OFF)
endif()
if(libstacktrail_unit_tests OR LIBSTACKTRAIL_FUZZING)
  include(cmake/libstacktrail-test-functions.cmake)
  include(cmake/libstacktrail-fuzz-targets.cmake)
endif()
if(libstacktrail_unit_tests)
  include(cmake/libstacktrail-unit-tests.cmake)
endif()

# --- Platform directory -----------------------------------------------------------
# The one place where a subdirectory of the sources gets its own
# CMakeLists.txt (CMK-11): it is added conditionally. It only contributes
# sources, unit tests and fuzz targets.
add_subdirectory(libstacktrail/${libstacktrail_platform})

# --- API reference ----------------------------------------------------------------
if(LIBSTACKTRAIL_BUILD_API_DOCS)
  include(cmake/libstacktrail-api-docs.cmake)
endif()

# --- Installation and package export -------------------------------------------
install(TARGETS libstacktrail EXPORT libstacktrail-targets
  FILE_SET HEADERS
  FILE_SET generated)
install(EXPORT libstacktrail-targets
  NAMESPACE   stacktrail::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libstacktrail)
configure_package_config_file(cmake/libstacktrail-config.cmake.in
  ${PROJECT_BINARY_DIR}/libstacktrail-config.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libstacktrail)
write_basic_package_version_file(${PROJECT_BINARY_DIR}/libstacktrail-config-version.cmake
  COMPATIBILITY ${libstacktrail_compatibility})
install(FILES
    ${PROJECT_BINARY_DIR}/libstacktrail-config.cmake
    ${PROJECT_BINARY_DIR}/libstacktrail-config-version.cmake
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libstacktrail)
install(FILES LICENSE
  DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/libstacktrail)

# --- Functional tests -------------------------------------------------------------
if(BUILD_TESTING AND LIBSTACKTRAIL_BUILD_TESTS)
  if(NOT libstacktrail_unit_tests)
    message(STATUS "libstacktrail: shared build, unit tests skipped (functional tests still run)")
  endif()
  add_subdirectory(tests)
endif()
