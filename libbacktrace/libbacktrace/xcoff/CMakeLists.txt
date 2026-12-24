# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

# Added conditionally from the package root (LIBBACKTRACE_PLATFORM).
# Contributes sources and unit tests to the package target only: the target,
# its file sets and all properties are owned by the package root.
target_sources(libbacktrace PRIVATE xcoff.c)
if(libbacktrace_unit_tests)
  libbacktrace_add_unit_test(xcoff.test.c SOURCES ${PROJECT_SOURCE_DIR}/libbacktrace/testing/object_file.c)
  # The other size too: the file is what counts, not the size of the target.
  if(libbacktrace_xcoff_size EQUAL 64)
    libbacktrace_add_unit_test(xcoff.test.c VARIANT 32 LIBRARY libbacktrace_format_xcoff_32
      DEFINITIONS BACKTRACE_XCOFF_SIZE=32
      SOURCES ${PROJECT_SOURCE_DIR}/libbacktrace/testing/object_file.c)
  endif()
endif()
