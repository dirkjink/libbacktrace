# SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

# Added conditionally from the package root (LIBSTACKTRAIL_PLATFORM).
# Contributes sources, unit tests and fuzz targets to the package target
# only: the target, its file sets and all properties are owned by the package
# root.
target_sources(libstacktrail PRIVATE elf.c elf_decompress.c)

if(libstacktrail_unit_tests OR LIBSTACKTRAIL_FUZZING)
  libstacktrail_add_fuzz_target(elf_lzma.fuzz.c)
  libstacktrail_add_fuzz_target(elf_zlib.fuzz.c)
  libstacktrail_add_fuzz_target(elf_zstd.fuzz.c)
endif()
if(NOT libstacktrail_unit_tests)
  return()
endif()

# The decompressors, compared with the original libraries where installed;
# cmake/libstacktrail-unit-tests.cmake looks for them.
foreach(test IN ITEMS "zlib;z;ZLIB" "zstd;zstd;ZSTD" "lzma;lzma;LIBLZMA")
  list(GET test 0 name)
  list(GET test 1 library)
  list(GET test 2 macro)
  set(definitions DEFINITIONS LIBSTACKTRAIL_TEST_DATA_DIR="${PROJECT_SOURCE_DIR}/tests/data")
  set(libraries)
  if(LIBSTACKTRAIL_HAVE_${macro})
    list(APPEND definitions HAVE_${macro}=1)
    set(libraries LIBRARIES ${library})
  endif()
  libstacktrail_add_unit_test(elf_${name}.test.c ${definitions} ${libraries}
    SOURCES ${PROJECT_SOURCE_DIR}/libstacktrail/testing/compressed_sample.c)
  libstacktrail_add_unit_test(elf_${name}.test.c VARIANT alloc
    LIBRARY libstacktrail_alloc ${definitions} ${libraries}
    SOURCES ${PROJECT_SOURCE_DIR}/libstacktrail/testing/compressed_sample.c)
endforeach()
