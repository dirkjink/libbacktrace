# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

# Compiles one source and passes only if the compiler rejects it with the
# expected diagnostic, for the tests of libstacktrail/private/platform_config.h in
# cmake/libstacktrail-unit-tests.cmake (rule PLAT-6). CTest's WILL_FAIL
# would pass on any failure: a mistyped path or a missing include directory
# would count as the expected error.
#
#   cmake -DCOMPILER=<c compiler> -DINCLUDE_DIR=<dir> "-DOPTIONS=<option> ..."
#         -DSOURCE=<file> "-DEXPECTED=<regular expression>"
#         -P libstacktrail-expect-compile-error.cmake
#
# Checks the syntax only, as C17 with GCC's and Clang's options (TOOL-5);
# <option> ... are further options without spaces, such as -D and -U. Passes
# if the compiler exits with an error and its diagnostics match
# <regular expression>.
separate_arguments(options UNIX_COMMAND "${OPTIONS}")
execute_process(
  COMMAND "${COMPILER}" -std=c17 -fsyntax-only "-I${INCLUDE_DIR}" ${options} "${SOURCE}"
  RESULT_VARIABLE result
  OUTPUT_VARIABLE output
  ERROR_VARIABLE output)
if(result STREQUAL "0")
  message(FATAL_ERROR "${SOURCE} compiled, but must not")
endif()
if(NOT output MATCHES "${EXPECTED}")
  message(FATAL_ERROR "${SOURCE} did not compile, but without a diagnostic that matches '${EXPECTED}':\n${output}")
endif()
message(STATUS "${SOURCE} did not compile, as expected")
