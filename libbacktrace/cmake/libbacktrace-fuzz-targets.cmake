# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

# The fuzz targets of libbacktrace (rule TEST-8). libbacktrace/dwarf.fuzz.c is
# the target libbacktrace.dwarf.fuzz:
# - with LIBBACKTRACE_FUZZING (Clang, preset "fuzz"): a libFuzzer executable,
#   which the Fuzz workflow runs every night;
# - otherwise a test that replays the empty input and the corpus in
#   fuzz/corpus/<target>/.
#
# On ELF systems only: the code under test is elf.c and dwarf.c, and the
# replay reads directories with POSIX.
if(NOT libbacktrace_format STREQUAL "elf")
  return()
endif()

# The library variant releases what an input has allocated
# (testing/fuzz_alloc.c).
libbacktrace_add_variant(fuzz ${libbacktrace_unwind_sources} libbacktrace/elf/elf.c
  libbacktrace/read.c libbacktrace/testing/fuzz_alloc.c)

function(libbacktrace_add_fuzz_target source)
  string(REGEX REPLACE "\\.c$" "" name "${source}")
  string(REPLACE "/" "." name "${name}")
  if(LIBBACKTRACE_FUZZING)
    add_executable(${name} ${source})
    target_link_options(${name} PRIVATE -fsanitize=fuzzer)
  else()
    add_executable(${name} ${source} ${PROJECT_SOURCE_DIR}/fuzz/regression_main.c)
    add_test(NAME ${name} COMMAND ${name} ${PROJECT_SOURCE_DIR}/fuzz/corpus/${name})
    set_tests_properties(${name} PROPERTIES ${libbacktrace_test_environment})
  endif()
  target_link_libraries(${name} PRIVATE libbacktrace_fuzz)
  target_compile_definitions(${name} PRIVATE ${libbacktrace_feature_macros})
endfunction()

libbacktrace_add_fuzz_target(libbacktrace/dwarf.fuzz.c)
libbacktrace_add_fuzz_target(libbacktrace/elf/elf_lzma.fuzz.c)
libbacktrace_add_fuzz_target(libbacktrace/elf/elf_zlib.fuzz.c)
libbacktrace_add_fuzz_target(libbacktrace/elf/elf_zstd.fuzz.c)
