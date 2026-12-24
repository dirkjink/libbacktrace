# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

# Added conditionally from the package root (LIBBACKTRACE_PLATFORM).
# Contributes sources and unit tests to the package target only: the target,
# its file sets and all properties are owned by the package root.
target_sources(libbacktrace PRIVATE unknown.c)
if(libbacktrace_unit_tests)
  libbacktrace_add_unit_test(unknown.test.c SOURCES ${PROJECT_SOURCE_DIR}/libbacktrace/testing/object_file.c)
endif()
