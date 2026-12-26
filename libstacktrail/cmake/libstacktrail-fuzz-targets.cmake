# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

# The fuzz targets of libstacktrail (rule TEST-8). libstacktrail/dwarf.fuzz.c is
# the target libstacktrail.dwarf.fuzz:
# - with LIBSTACKTRAIL_FUZZING (Clang, preset "fuzz"): a libFuzzer executable,
#   which the Fuzz workflow runs every night;
# - otherwise a test that replays the empty input and the corpus in
#   fuzz/corpus/<target>/.
#
# Those of the decompressors are in libstacktrail/elf/CMakeLists.txt.
#
# On ELF systems only: the internal functions under test are those of elf/, and
# the replay reads directories with POSIX. The readers of all formats run there.
if(NOT libstacktrail_platform STREQUAL "elf")
  return()
endif()

# The library variant releases what an input has allocated
# (testing/fuzz_alloc.c).
libstacktrail_add_variant(fuzz ${libstacktrail_unwind_sources} libstacktrail/elf/elf.c
  libstacktrail/read.c libstacktrail/testing/fuzz_alloc.c)

libstacktrail_add_fuzz_target(libstacktrail/dwarf.fuzz.c)

# The reader of each format, with a whole file.
foreach(format IN ITEMS elf macho pecoff)
  set(library libstacktrail_fuzz)
  if(NOT format STREQUAL "elf")
    set(library libstacktrail_fuzz_${format})
    libstacktrail_add_variant(fuzz_${format} ${libstacktrail_unwind_sources}
      libstacktrail/${format}/${format}.c libstacktrail/read.c libstacktrail/testing/fuzz_alloc.c)
  endif()
  libstacktrail_add_fuzz_target(libstacktrail/${format}/${format}.fuzz.c LIBRARY ${library}
    SOURCES ${PROJECT_SOURCE_DIR}/libstacktrail/testing/fuzz_file.c)
endforeach()
