// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libbacktrace/private/platform_config.h>

// The values expected come from cmake/libbacktrace-unit-tests.cmake, from
// CMake's own view of the toolchain. Read in #if, as code reads them; the
// same file with a flag name that does not exist must not compile.
#if LIBBACKTRACE_IS(LIBBACKTRACE_TEST_EXPECTED_ORDER)
enum { EXPECTED_ORDER_IS_SET = 1 };
#else
enum { EXPECTED_ORDER_IS_SET = 0 };
#endif

#if LIBBACKTRACE_IS(DOS_PATHS) == LIBBACKTRACE_TEST_EXPECTED_DOS_PATHS
enum { DOS_PATHS_MATCH = 1 };
#else
enum { DOS_PATHS_MATCH = 0 };
#endif

int main(void) {
  // What is tested: the platform configuration header reports what CMake
  //   found out about the target of this build.
  // Success criteria: the flag of CMake's byte order is 1 and the other one
  //   0, DOS_PATHS is 1 on Windows and Cygwin only, and at most one
  //   processor flag is 1.
  // Why it matters: the flags choose how debug information is decompressed
  //   and how file names are joined. A wrong one gives wrong file names, or
  //   garbage, without a message.
  const int orders = LIBBACKTRACE_IS(ORDER_LITTLE) + LIBBACKTRACE_IS(ORDER_BIG);
  const int processors = LIBBACKTRACE_IS(CPU_X86_64) +
                         LIBBACKTRACE_IS(CPU_X86) + LIBBACKTRACE_IS(CPU_ARM64) +
                         LIBBACKTRACE_IS(CPU_ARM) + LIBBACKTRACE_IS(CPU_PPC64) +
                         LIBBACKTRACE_IS(CPU_PPC);
  return EXPECTED_ORDER_IS_SET && DOS_PATHS_MATCH && orders == 1 &&
                 processors <= 1
             ? 0
             : 1;
}
