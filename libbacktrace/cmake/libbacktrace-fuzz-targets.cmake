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
# Those of the decompressors are in libbacktrace/elf/CMakeLists.txt.
#
# On ELF systems only: the internal functions under test are those of elf/, and
# the replay reads directories with POSIX. The readers of all formats run there.
if(NOT libbacktrace_platform STREQUAL "elf")
  return()
endif()

# The library variant releases what an input has allocated
# (testing/fuzz_alloc.c).
libbacktrace_add_variant(fuzz ${libbacktrace_unwind_sources} libbacktrace/elf/elf.c
  libbacktrace/read.c libbacktrace/testing/fuzz_alloc.c)

libbacktrace_add_fuzz_target(libbacktrace/dwarf.fuzz.c)

# The reader of each format, with a whole file.
foreach(format IN ITEMS elf macho pecoff)
  set(library libbacktrace_fuzz)
  if(NOT format STREQUAL "elf")
    set(library libbacktrace_fuzz_${format})
    libbacktrace_add_variant(fuzz_${format} ${libbacktrace_unwind_sources}
      libbacktrace/${format}/${format}.c libbacktrace/read.c libbacktrace/testing/fuzz_alloc.c)
  endif()
  libbacktrace_add_fuzz_target(libbacktrace/${format}/${format}.fuzz.c LIBRARY ${library}
    SOURCES ${PROJECT_SOURCE_DIR}/libbacktrace/testing/fuzz_file.c)
endforeach()
