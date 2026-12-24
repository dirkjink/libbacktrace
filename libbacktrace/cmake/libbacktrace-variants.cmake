# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

# Variants of the library for the unit tests and the fuzz targets.

# AddressSanitizer without its search for leaks: a state is never released,
# by design of the API, and the tests keep what they collect until they end.
set(libbacktrace_test_environment ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0")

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
