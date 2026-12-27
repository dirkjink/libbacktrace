# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

# The functions that the package root and the platform directories add unit
# tests and fuzz targets with, and variants of the library for them.

find_program(LIBSTACKTRAIL_SH sh)
find_program(LIBSTACKTRAIL_OBJCOPY NAMES ${CMAKE_OBJCOPY} objcopy)
find_program(LIBSTACKTRAIL_READELF NAMES ${CMAKE_READELF} readelf)
find_program(LIBSTACKTRAIL_NM NAMES ${CMAKE_NM} nm)
find_program(LIBSTACKTRAIL_STRIP NAMES ${CMAKE_STRIP} strip)
find_program(LIBSTACKTRAIL_XZ xz)
find_program(LIBSTACKTRAIL_DWZ dwz)
find_program(LIBSTACKTRAIL_DSYMUTIL dsymutil)
# For programs for other systems. LLD is found through the directories of LLVM,
# because Debian and Ubuntu have ld64.lld only there, without a version.
file(GLOB libstacktrail_llvm_directories /usr/lib/llvm-*/bin)
list(SORT libstacktrail_llvm_directories COMPARE NATURAL ORDER DESCENDING)
find_program(LIBSTACKTRAIL_LD64_LLD ld64.lld PATHS ${libstacktrail_llvm_directories})
if(LIBSTACKTRAIL_LD64_LLD)
  # The other tools of the same version, if they are there.
  cmake_path(GET LIBSTACKTRAIL_LD64_LLD PARENT_PATH libstacktrail_llvm_hint)
endif()
find_program(LIBSTACKTRAIL_CLANG clang HINTS ${libstacktrail_llvm_hint} PATHS ${libstacktrail_llvm_directories})
find_program(LIBSTACKTRAIL_LLVM_NM llvm-nm HINTS ${libstacktrail_llvm_hint} PATHS ${libstacktrail_llvm_directories})
find_program(LIBSTACKTRAIL_LLVM_STRIP llvm-strip HINTS ${libstacktrail_llvm_hint} PATHS ${libstacktrail_llvm_directories})
find_program(LIBSTACKTRAIL_LLVM_DSYMUTIL dsymutil HINTS ${libstacktrail_llvm_hint} PATHS ${libstacktrail_llvm_directories})
find_program(LIBSTACKTRAIL_MINGW_GCC x86_64-w64-mingw32-gcc)
find_program(LIBSTACKTRAIL_MINGW_NM x86_64-w64-mingw32-nm)
find_program(LIBSTACKTRAIL_MINGW_STRIP x86_64-w64-mingw32-strip)
find_package(Threads)
# A directory for each configuration: the build IDs are the same in all of them.
set(libstacktrail_test_build_id_dir ${PROJECT_BINARY_DIR}/debug/$<CONFIG>/.build-id/)

# AddressSanitizer without its search for leaks: a state is never released,
# by design of the API, and the tests keep what they collect until they end. A
# damaged file can ask for more memory than there is: malloc() then returns NULL,
# also with ThreadSanitizer. A test that takes longer than the TIMEOUT in seconds has
# an endless loop: the slowest ones need a tenth of it, also with a sanitizer.
set(libstacktrail_test_properties TIMEOUT 300 ENVIRONMENT
  "ASAN_OPTIONS=detect_leaks=0:allocator_may_return_null=1\;TSAN_OPTIONS=allocator_may_return_null=1")

# libstacktrail_test_name(<variable> <source>): the name of a test, its path
# in the package with "." for "/" (CMK-7), also for a source that a platform
# directory names relative to itself.
function(libstacktrail_test_name variable source)
  cmake_path(ABSOLUTE_PATH source BASE_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
  cmake_path(RELATIVE_PATH source BASE_DIRECTORY ${PROJECT_SOURCE_DIR})
  string(REGEX REPLACE "\\.c$" "" name "${source}")
  string(REPLACE "/" "." name "${name}")
  set(${variable} ${name} PARENT_SCOPE)
endfunction()

# --- Variants of the library --------------------------------------------------------
# libstacktrail_configure_variant(<target>): what all of them are compiled with.
function(libstacktrail_configure_variant target)
  target_include_directories(${target} PUBLIC ${PROJECT_SOURCE_DIR} ${PROJECT_BINARY_DIR})
  target_compile_features(${target} PRIVATE c_std_17)
  target_compile_definitions(${target}
    PUBLIC LIBSTACKTRAIL_STATIC_DEFINE
    PRIVATE ${libstacktrail_feature_macros})
  if(LIBSTACKTRAIL_HAVE_UNWIND_TABLES)
    target_compile_options(${target} PRIVATE -funwind-tables)
  endif()
endfunction()

# libstacktrail_add_variant(<name> <source>...): the static library
# libstacktrail_<name> from the common sources and the given ones, relative to
# the package root; elf/elf.c brings its decompressors. Definitions that are added to it count for elf/elf.c only;
# every other source is compiled once for all variants.
function(libstacktrail_add_variant name)
  set(variant_sources ${libstacktrail_common_sources} ${ARGN})
  if("libstacktrail/elf/elf.c" IN_LIST variant_sources)
    list(APPEND variant_sources libstacktrail/elf/elf_decompress.c)
  endif()
  set(sources)
  foreach(source IN LISTS variant_sources)
    if(source STREQUAL "libstacktrail/elf/elf.c")
      list(APPEND sources ${PROJECT_SOURCE_DIR}/${source})
      continue()
    endif()
    string(MAKE_C_IDENTIFIER "${source}" objects)
    string(REGEX REPLACE "^libstacktrail_(.*)_c$" "libstacktrail_objects_\\1" objects "${objects}")
    if(NOT TARGET ${objects})
      add_library(${objects} OBJECT ${PROJECT_SOURCE_DIR}/${source})
      libstacktrail_configure_variant(${objects})
    endif()
    list(APPEND sources $<TARGET_OBJECTS:${objects}>)
  endforeach()
  add_library(libstacktrail_${name} STATIC ${sources})
  libstacktrail_configure_variant(libstacktrail_${name})
  target_link_libraries(libstacktrail_${name} PRIVATE ${libstacktrail_unwind_libraries})
  # Without a source of its own, CMake does not know the language.
  set_target_properties(libstacktrail_${name} PROPERTIES LINKER_LANGUAGE C)
endfunction()

# --- Unit tests ---------------------------------------------------------------------
# libstacktrail_add_unit_test(<source> [VARIANT <variant>] [LIBRARY <target>]
#   [OPTIONS <compile option>...] [LINK_OPTIONS <option>...]
#   [LIBRARIES <library>...] [DEFINITIONS <definition>...]
#   [SOURCES <source>...] [NO_TEST])
# NO_TEST builds the program only, as input of libstacktrail_add_processed_test().
# Every test has debug information, whatever the build type: it is what the
# tests look for.
function(libstacktrail_add_unit_test source)
  cmake_parse_arguments(PARSE_ARGV 1 arg "NO_TEST" "VARIANT;LIBRARY"
    "OPTIONS;LINK_OPTIONS;LIBRARIES;DEFINITIONS;SOURCES")
  libstacktrail_test_name(name ${source})
  if(arg_VARIANT)
    string(APPEND name ".${arg_VARIANT}")
  endif()
  if(NOT arg_LIBRARY)
    set(arg_LIBRARY libstacktrail)
  endif()
  add_executable(${name} ${source} ${PROJECT_SOURCE_DIR}/libstacktrail/testing/testlib.c ${arg_SOURCES})
  target_link_libraries(${name} PRIVATE ${arg_LIBRARY} ${arg_LIBRARIES})
  target_compile_features(${name} PRIVATE c_std_17)
  target_compile_definitions(${name} PRIVATE ${libstacktrail_feature_macros} ${arg_DEFINITIONS})
  # The tests check some results with assert(), also in a Release build.
  target_compile_options(${name} PRIVATE -g -UNDEBUG ${arg_OPTIONS})
  if(LIBSTACKTRAIL_HAVE_UNWIND_TABLES)
    target_compile_options(${name} PRIVATE -funwind-tables)
  endif()
  target_link_options(${name} PRIVATE ${arg_LINK_OPTIONS})
  if(libstacktrail_platform STREQUAL "macho" AND LIBSTACKTRAIL_DSYMUTIL)
    add_custom_command(TARGET ${name} POST_BUILD
      COMMAND ${LIBSTACKTRAIL_DSYMUTIL} $<TARGET_FILE:${name}> VERBATIM)
  endif()
  if(NOT arg_NO_TEST)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES ${libstacktrail_test_properties})
  endif()
endfunction()

# libstacktrail_add_processed_test(<test target> <kind>): runs a copy of the
# program that tools/process_test_binary.sh has changed as <kind> says.
function(libstacktrail_add_processed_test target kind)
  set(name ${target}.${kind})
  set(output ${PROJECT_BINARY_DIR}/processed/$<CONFIG>/${name}${CMAKE_EXECUTABLE_SUFFIX})
  add_custom_command(OUTPUT ${output}
    COMMAND ${CMAKE_COMMAND} -E env
      OBJCOPY=${LIBSTACKTRAIL_OBJCOPY} READELF=${LIBSTACKTRAIL_READELF} NM=${LIBSTACKTRAIL_NM}
      XZ=${LIBSTACKTRAIL_XZ} DWZ=${LIBSTACKTRAIL_DWZ} BUILD_ID_DIR=${libstacktrail_test_build_id_dir}
      REQUIRE_ALL_TESTS=$<BOOL:${LIBSTACKTRAIL_REQUIRE_ALL_TESTS}>
      ${LIBSTACKTRAIL_SH} ${PROJECT_SOURCE_DIR}/tools/process_test_binary.sh
      ${kind} $<TARGET_FILE:${target}> ${output}
    DEPENDS ${target}
      ${PROJECT_SOURCE_DIR}/tools/process_test_binary.sh
      ${PROJECT_SOURCE_DIR}/tools/install_debuginfo_for_buildid.sh
    COMMENT "Processing ${name}"
    VERBATIM)
  add_custom_target(${name} ALL DEPENDS ${output})
  # Rationale: in the source of ${target}
  add_test(NAME ${name} COMMAND ${output})
  set_tests_properties(${name} PROPERTIES ${libstacktrail_test_properties} SKIP_RETURN_CODE 77)
endfunction()

# --- Fuzz targets -------------------------------------------------------------------
# libstacktrail_add_fuzz_target(<source> [LIBRARY <target>] [SOURCES <source>...]),
# see cmake/libstacktrail-fuzz-targets.cmake.
function(libstacktrail_add_fuzz_target source)
  cmake_parse_arguments(PARSE_ARGV 1 arg "" "LIBRARY" "SOURCES")
  if(NOT arg_LIBRARY)
    set(arg_LIBRARY libstacktrail_fuzz)
  endif()
  libstacktrail_test_name(name ${source})
  if(LIBSTACKTRAIL_FUZZING)
    add_executable(${name} ${source} ${arg_SOURCES})
    target_link_options(${name} PRIVATE -fsanitize=fuzzer)
  else()
    add_executable(${name} ${source} ${arg_SOURCES} ${PROJECT_SOURCE_DIR}/fuzz/regression_main.c)
    add_test(NAME ${name} COMMAND ${name} ${PROJECT_SOURCE_DIR}/fuzz/corpus/${name})
    set_tests_properties(${name} PROPERTIES ${libstacktrail_test_properties})
  endif()
  target_link_libraries(${name} PRIVATE ${arg_LIBRARY})
  target_compile_features(${name} PRIVATE c_std_17)
  target_compile_definitions(${name} PRIVATE ${libstacktrail_feature_macros})
endfunction()
