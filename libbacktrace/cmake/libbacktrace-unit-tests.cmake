# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

# The unit tests of libbacktrace. Most of them check the backtrace of their
# own program, so one source is built several times: against variants of the
# library, with other debug information, and with the debug information
# removed, compressed or moved to another file.
#
# A test is named like its source (CMK-7), a variant after a further dot:
# libbacktrace.backtrace.test, libbacktrace.backtrace.test.alloc.

include(CheckLibraryExists)
include(CheckLinkerFlag)

find_program(LIBBACKTRACE_SH sh)
find_program(LIBBACKTRACE_OBJCOPY NAMES ${CMAKE_OBJCOPY} objcopy)
find_program(LIBBACKTRACE_READELF NAMES ${CMAKE_READELF} readelf)
find_program(LIBBACKTRACE_NM NAMES ${CMAKE_NM} nm)
find_program(LIBBACKTRACE_XZ xz)
find_program(LIBBACKTRACE_DWZ dwz)
find_program(LIBBACKTRACE_DSYMUTIL dsymutil)
find_package(Threads)

set(libbacktrace_is_elf OFF)
if(libbacktrace_format STREQUAL "elf")
  set(libbacktrace_is_elf ON)
endif()
# AddressSanitizer without its search for leaks: a state is never released,
# by design of the API, and the tests keep what they collect until they end.
set(libbacktrace_test_environment ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0")
set(libbacktrace_test_build_id_dir ${PROJECT_BINARY_DIR}/debug/.build-id/)

# --- Variants of the library --------------------------------------------------------
# libbacktrace_add_variant(<name> <source>...): the static library
# libbacktrace_<name> from the common sources and the given ones.
function(libbacktrace_add_variant name)
  add_library(libbacktrace_${name} STATIC ${libbacktrace_common_sources} ${ARGN})
  target_include_directories(libbacktrace_${name} PUBLIC ${PROJECT_SOURCE_DIR} ${PROJECT_BINARY_DIR})
  target_compile_features(libbacktrace_${name} PUBLIC c_std_17)
  target_compile_definitions(libbacktrace_${name}
    PUBLIC LIBBACKTRACE_STATIC_DEFINE
    PRIVATE ${libbacktrace_feature_macros})
  if(LIBBACKTRACE_HAVE_UNWIND_TABLES)
    target_compile_options(libbacktrace_${name} PRIVATE -funwind-tables)
  endif()
endfunction()

# malloc() and read() instead of mmap().
libbacktrace_add_variant(alloc ${libbacktrace_unwind_sources} ${libbacktrace_format_sources}
  libbacktrace/read.c libbacktrace/alloc.c)
# Allocations that fail on request.
libbacktrace_add_variant(instrumented_alloc ${libbacktrace_unwind_sources} ${libbacktrace_format_sources}
  libbacktrace/read.c libbacktrace/testing/instrumented_alloc.c)

# --- Tests ----------------------------------------------------------------------------
# libbacktrace_add_unit_test(<source> [VARIANT <variant>] [LIBRARY <target>]
#   [OPTIONS <compile option>...] [LINK_OPTIONS <option>...]
#   [LIBRARIES <library>...] [DEFINITIONS <definition>...]
#   [SOURCES <source>...] [NO_TEST])
# NO_TEST builds the program only, as input of libbacktrace_add_processed_test().
# Every test has debug information, whatever the build type: it is what the
# tests look for.
function(libbacktrace_add_unit_test source)
  cmake_parse_arguments(PARSE_ARGV 1 arg "NO_TEST" "VARIANT;LIBRARY"
    "OPTIONS;LINK_OPTIONS;LIBRARIES;DEFINITIONS;SOURCES")
  string(REGEX REPLACE "\\.c$" "" name "${source}")
  string(REPLACE "/" "." name "${name}")
  if(arg_VARIANT)
    string(APPEND name ".${arg_VARIANT}")
  endif()
  if(NOT arg_LIBRARY)
    set(arg_LIBRARY libbacktrace)
  endif()
  add_executable(${name} ${source} libbacktrace/testing/testlib.c ${arg_SOURCES})
  target_link_libraries(${name} PRIVATE ${arg_LIBRARY} ${arg_LIBRARIES})
  target_compile_definitions(${name} PRIVATE ${libbacktrace_feature_macros} ${arg_DEFINITIONS})
  # The tests check some results with assert(), also in a Release build.
  target_compile_options(${name} PRIVATE -g -UNDEBUG ${arg_OPTIONS})
  if(LIBBACKTRACE_HAVE_UNWIND_TABLES)
    target_compile_options(${name} PRIVATE -funwind-tables)
  endif()
  target_link_options(${name} PRIVATE ${arg_LINK_OPTIONS})
  if(libbacktrace_format STREQUAL "macho" AND LIBBACKTRACE_DSYMUTIL)
    add_custom_command(TARGET ${name} POST_BUILD
      COMMAND ${LIBBACKTRACE_DSYMUTIL} $<TARGET_FILE:${name}> VERBATIM)
  endif()
  if(NOT arg_NO_TEST)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES ${libbacktrace_test_environment})
  endif()
endfunction()

# libbacktrace_add_processed_test(<test target> <kind>): runs a copy of the
# program that tools/process_test_binary.sh has changed as <kind> says.
function(libbacktrace_add_processed_test target kind)
  set(name ${target}.${kind})
  set(output ${PROJECT_BINARY_DIR}/processed/$<CONFIG>/${name}${CMAKE_EXECUTABLE_SUFFIX})
  add_custom_command(OUTPUT ${output}
    COMMAND ${CMAKE_COMMAND} -E env
      OBJCOPY=${LIBBACKTRACE_OBJCOPY} READELF=${LIBBACKTRACE_READELF} NM=${LIBBACKTRACE_NM}
      XZ=${LIBBACKTRACE_XZ} DWZ=${LIBBACKTRACE_DWZ} BUILD_ID_DIR=${libbacktrace_test_build_id_dir}
      ${LIBBACKTRACE_SH} ${PROJECT_SOURCE_DIR}/tools/process_test_binary.sh
      ${kind} $<TARGET_FILE:${target}> ${output}
    DEPENDS ${target}
      ${PROJECT_SOURCE_DIR}/tools/process_test_binary.sh
      ${PROJECT_SOURCE_DIR}/tools/install_debuginfo_for_buildid.sh
    COMMENT "Processing ${name}"
    VERBATIM)
  add_custom_target(${name} ALL DEPENDS ${output})
  # Rationale: in the source of ${target}
  add_test(NAME ${name} COMMAND ${output})
  set_tests_properties(${name} PROPERTIES ${libbacktrace_test_environment})
endfunction()

# --- Every platform ---------------------------------------------------------------------
foreach(variant IN ITEMS "" alloc)
  if(variant)
    set(library VARIANT ${variant} LIBRARY libbacktrace_${variant})
    set(dot .)
    set(o)
  else()
    set(library)
    set(dot)
    set(o OPTIONS -O)
  endif()
  libbacktrace_add_unit_test(libbacktrace/backtrace.test.c ${library} ${o})
  libbacktrace_add_unit_test(libbacktrace/dwarf.test.c ${library})
  libbacktrace_add_unit_test(libbacktrace/sort.test.c ${library})
  # A function from a source file in another directory: a copy in the build
  # directory gives the line table a second directory.
  configure_file(libbacktrace/testing/fileline_other_directory.c
    ${PROJECT_BINARY_DIR}/generated/fileline_other_directory.c COPYONLY)
  libbacktrace_add_unit_test(libbacktrace/fileline.test.c ${library}
    SOURCES ${PROJECT_BINARY_DIR}/generated/fileline_other_directory.c)
  if(CMAKE_USE_PTHREADS_INIT)
    libbacktrace_add_unit_test(libbacktrace/threads.test.c ${library} LIBRARIES Threads::Threads)
  endif()
endforeach()
libbacktrace_add_unit_test(libbacktrace/moredata.test.c OPTIONS -O)
libbacktrace_add_unit_test(libbacktrace/symtab.test.c OPTIONS -O)

libbacktrace_add_unit_test(libbacktrace/alloc.test.c LIBRARY libbacktrace_instrumented_alloc NO_TEST)
if(LIBBACKTRACE_SH)
  # What is tested: libbacktrace when an allocation fails.
  # Success criteria: for each allocation of a backtrace that is made to
  #   fail, the program ends without a crash (tools/run_alloc_test.sh).
  # Why it matters: backtraces are made when something is wrong already; out
  #   of memory must not turn into a crash or an endless loop.
  add_test(NAME libbacktrace.alloc.test COMMAND ${LIBBACKTRACE_SH}
    ${PROJECT_SOURCE_DIR}/tools/run_alloc_test.sh $<TARGET_FILE:libbacktrace.alloc.test>)
  set_tests_properties(libbacktrace.alloc.test PROPERTIES ${libbacktrace_test_environment})
endif()

# Each object file format compiles and reports an error, not a crash, for a
# file in another format, on every platform.
foreach(format IN ITEMS elf_32 elf_64 macho pecoff unknown xcoff_32 xcoff_64)
  string(REGEX MATCH "^[a-z]+" base ${format})
  string(REGEX MATCH "[0-9]+$" size ${format})
  libbacktrace_add_variant(format_${format} ${libbacktrace_unwind_sources} libbacktrace/${base}.c
    ${libbacktrace_view_sources} ${libbacktrace_alloc_sources})
  if(size)
    string(TOUPPER ${base} macro)
    target_compile_definitions(libbacktrace_format_${format} PRIVATE BACKTRACE_${macro}_SIZE=${size})
  endif()
  libbacktrace_add_unit_test(libbacktrace/format.test.c VARIANT ${format}
    LIBRARY libbacktrace_format_${format})
endforeach()

# --- Platform configuration ---------------------------------------------------------
# private/platform_config.h is the one file that tests the compiler's and the
# platform's macros (PLAT-4). Its test compares the flags with what CMake
# found; the tests below it show that a mistake does not compile (PLAT-6).
if(CMAKE_C_BYTE_ORDER STREQUAL "BIG_ENDIAN")
  set(libbacktrace_expected_order ORDER_BIG)
else()
  set(libbacktrace_expected_order ORDER_LITTLE)
endif()
if(WIN32 OR CYGWIN)
  set(libbacktrace_expected_dos_paths 1)
else()
  set(libbacktrace_expected_dos_paths 0)
endif()
set(libbacktrace_platform_config ${PROJECT_SOURCE_DIR}/libbacktrace/private/platform_config)
libbacktrace_add_unit_test(libbacktrace/private/platform_config.test.c DEFINITIONS
  LIBBACKTRACE_TEST_EXPECTED_ORDER=${libbacktrace_expected_order}
  LIBBACKTRACE_TEST_EXPECTED_DOS_PATHS=${libbacktrace_expected_dos_paths})
set(libbacktrace_compile_check ${CMAKE_COMMAND}
  -DCOMPILER=${CMAKE_C_COMPILER} -DINCLUDE_DIR=${PROJECT_SOURCE_DIR})
set(libbacktrace_compile_check_script -P ${PROJECT_SOURCE_DIR}/cmake/libbacktrace-expect-compile-error.cmake)

# What is tested: a flag name that does not exist, read in #if.
# Success criteria: platform_config.test.c with the flag ORDER_LITTEL does
#   not compile, and the diagnostic is the preprocessor's (GCC: "missing
#   binary operator", Clang: the undefined LIBBACKTRACE_FLAG_ORDER_LITTEL).
# Why it matters: with #ifdef, a mistyped name is false and the code
#   silently takes the other branch (PLAT-5).
add_test(NAME libbacktrace.private.platform_config.unknown-flag
  COMMAND ${libbacktrace_compile_check}
    "-DOPTIONS=-DLIBBACKTRACE_TEST_EXPECTED_ORDER=ORDER_LITTEL -DLIBBACKTRACE_TEST_EXPECTED_DOS_PATHS=0"
    -DSOURCE=${libbacktrace_platform_config}.test.c
    "-DEXPECTED=missing binary operator|LIBBACKTRACE_FLAG_ORDER_LITTEL"
    ${libbacktrace_compile_check_script})

# What is tested: a file that reads a flag without including the header.
# Success criteria: platform_config_not_included.c does not compile, and the
#   diagnostic is the preprocessor's (GCC: "missing binary operator", Clang:
#   the undefined LIBBACKTRACE_IS).
# Why it matters: a forgotten include would otherwise make every flag false
#   in that file (PLAT-5).
add_test(NAME libbacktrace.private.platform_config.not-included
  COMMAND ${libbacktrace_compile_check}
    -DSOURCE=${libbacktrace_platform_config}_not_included.c
    "-DEXPECTED=missing binary operator|LIBBACKTRACE_IS"
    ${libbacktrace_compile_check_script})

# What is tested: the header with a compiler that it does not know, simulated
#   by removing the macro __GNUC__.
# Success criteria: platform_config.test.c does not compile, with the
#   header's own message "unsupported compiler".
# Why it matters: the code needs attributes and builtin functions of GCC and
#   Clang; another compiler must stop the build with a clear message (PLAT-4).
add_test(NAME libbacktrace.private.platform_config.unsupported-compiler
  COMMAND ${libbacktrace_compile_check}
    "-DOPTIONS=-U__GNUC__ -DLIBBACKTRACE_TEST_EXPECTED_ORDER=${libbacktrace_expected_order} -DLIBBACKTRACE_TEST_EXPECTED_DOS_PATHS=${libbacktrace_expected_dos_paths}"
    -DSOURCE=${libbacktrace_platform_config}.test.c
    "-DEXPECTED=unsupported compiler"
    ${libbacktrace_compile_check_script})

check_c_compiler_flag(-gdwarf-5 LIBBACKTRACE_HAVE_DWARF5)
if(LIBBACKTRACE_HAVE_DWARF5)
  libbacktrace_add_unit_test(libbacktrace/backtrace.test.c VARIANT dwarf5 OPTIONS -gdwarf-5)
  libbacktrace_add_unit_test(libbacktrace/backtrace.test.c VARIANT dwarf5-alloc
    LIBRARY libbacktrace_alloc OPTIONS -gdwarf-5)
endif()

# --- Debug information in another file ----------------------------------------------------
if(LIBBACKTRACE_SH AND LIBBACKTRACE_OBJCOPY AND NOT libbacktrace_format STREQUAL "macho")
  foreach(kind IN ITEMS gnudebuglink gnudebuglinkfull)
    libbacktrace_add_processed_test(libbacktrace.backtrace.test ${kind})
    if(libbacktrace_format STREQUAL "pecoff")
      # Not implemented for PE/COFF: upstream issue #173.
      set_tests_properties(libbacktrace.backtrace.test.${kind} PROPERTIES WILL_FAIL ON)
    endif()
  endforeach()
endif()

if(NOT libbacktrace_is_elf)
  return()
endif()

# --- ELF only -------------------------------------------------------------------------------
check_c_compiler_flag(-flto LIBBACKTRACE_HAVE_LTO)
if(LIBBACKTRACE_HAVE_LTO)
  libbacktrace_add_unit_test(libbacktrace/backtrace.test.c VARIANT lto OPTIONS -O -flto LINK_OPTIONS -flto)
endif()

# Compressed debug sections.
foreach(format IN ITEMS zlib-gnu zlib-gabi zstd)
  string(MAKE_C_IDENTIFIER LIBBACKTRACE_LINKER_COMPRESSES_${format} supported)
  check_linker_flag(C LINKER:--compress-debug-sections=${format} ${supported})
  if(${supported})
    libbacktrace_add_unit_test(libbacktrace/backtrace.test.c VARIANT ${format}
      LINK_OPTIONS LINKER:--compress-debug-sections=${format})
    libbacktrace_add_unit_test(libbacktrace/backtrace.test.c VARIANT ${format}-alloc
      LIBRARY libbacktrace_alloc LINK_OPTIONS LINKER:--compress-debug-sections=${format})
  endif()
endforeach()

# The decompressors, compared with the original libraries where installed.
check_library_exists(z compress "" LIBBACKTRACE_HAVE_ZLIB)
check_library_exists(zstd ZSTD_compress "" LIBBACKTRACE_HAVE_ZSTD)
check_library_exists(lzma lzma_auto_decoder "" LIBBACKTRACE_HAVE_LIBLZMA)
foreach(test IN ITEMS "zlib;z;ZLIB" "zstd;zstd;ZSTD" "lzma;lzma;LIBLZMA")
  list(GET test 0 name)
  list(GET test 1 library)
  list(GET test 2 macro)
  set(definitions DEFINITIONS LIBBACKTRACE_TEST_DATA_DIR="${PROJECT_SOURCE_DIR}/tests/data")
  set(libraries)
  if(LIBBACKTRACE_HAVE_${macro})
    list(APPEND definitions HAVE_${macro}=1)
    set(libraries LIBRARIES ${library})
  endif()
  libbacktrace_add_unit_test(libbacktrace/elf_${name}.test.c ${definitions} ${libraries})
  libbacktrace_add_unit_test(libbacktrace/elf_${name}.test.c VARIANT alloc
    LIBRARY libbacktrace_alloc ${definitions} ${libraries})
endforeach()

if(NOT LIBBACKTRACE_SH OR NOT LIBBACKTRACE_OBJCOPY)
  return()
endif()

# A program without debug information; linked statically, so that no shared
# library has any either.
cmake_push_check_state(RESET)
set(CMAKE_REQUIRED_LINK_OPTIONS -static)
check_c_source_compiles("int main(void) { return 0; }" LIBBACKTRACE_LINKS_STATICALLY)
cmake_pop_check_state()
libbacktrace_add_unit_test(libbacktrace/stripped.test.c NO_TEST OPTIONS -O
  LINK_OPTIONS $<$<BOOL:${LIBBACKTRACE_LINKS_STATICALLY}>:-static>)
libbacktrace_add_processed_test(libbacktrace.stripped.test stripped)

if(LIBBACKTRACE_DWZ)
  libbacktrace_add_processed_test(libbacktrace.backtrace.test dwz)
  libbacktrace_add_processed_test(libbacktrace.backtrace.test dwz-gnudebuglink)
endif()
if(LIBBACKTRACE_XZ AND LIBBACKTRACE_NM)
  libbacktrace_add_processed_test(libbacktrace.symtab.test minidebug)
endif()

# Debug files found by build ID, in a directory of the build tree.
check_linker_flag(C LINKER:--build-id LIBBACKTRACE_HAVE_BUILD_ID)
if(LIBBACKTRACE_HAVE_BUILD_ID AND LIBBACKTRACE_READELF)
  libbacktrace_add_variant(elf_for_test ${libbacktrace_unwind_sources} libbacktrace/elf.c
    ${libbacktrace_view_sources} ${libbacktrace_alloc_sources})
  target_compile_definitions(libbacktrace_elf_for_test PRIVATE
    SYSTEM_BUILD_ID_DIR="${libbacktrace_test_build_id_dir}")
  # A program and a build ID of its own per kind: equal programs would get
  # the same ID and overwrite each other's debug file.
  foreach(kind IN ITEMS buildid buildidfull)
    string(SHA1 build_id ${kind})
    set(build_id_option LINKER:--build-id=0x${build_id})
    libbacktrace_add_unit_test(libbacktrace/backtrace.test.c VARIANT ${kind}-input NO_TEST
      LIBRARY libbacktrace_elf_for_test LINK_OPTIONS ${build_id_option})
    libbacktrace_add_processed_test(libbacktrace.backtrace.test.${kind}-input ${kind})
    if(LIBBACKTRACE_DWZ)
      string(SHA1 build_id dwz-${kind})
      set(build_id_option LINKER:--build-id=0x${build_id})
      libbacktrace_add_unit_test(libbacktrace/backtrace.test.c VARIANT dwz-${kind}-input NO_TEST
        LIBRARY libbacktrace_elf_for_test LINK_OPTIONS ${build_id_option})
      libbacktrace_add_processed_test(libbacktrace.backtrace.test.dwz-${kind}-input dwz-${kind})
    endif()
  endforeach()
  if(LIBBACKTRACE_XZ AND LIBBACKTRACE_NM)
    string(SHA1 build_id minidebug2)
    libbacktrace_add_unit_test(libbacktrace/symtab.test.c VARIANT minidebug2-input NO_TEST OPTIONS -O
      LIBRARY libbacktrace_elf_for_test LINK_OPTIONS LINKER:--build-id=0x${build_id})
    libbacktrace_add_processed_test(libbacktrace.symtab.test.minidebug2-input minidebug2)
  endif()
endif()
