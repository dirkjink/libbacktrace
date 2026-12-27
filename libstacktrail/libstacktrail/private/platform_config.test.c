// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/platform_config.h>

// The values expected come from cmake/libstacktrail-unit-tests.cmake, from
// CMake's own view of the toolchain. Read in #if, as code reads them; the
// same file with a flag name that does not exist must not compile.
#if LIBSTACKTRAIL_IS(LIBSTACKTRAIL_TEST_EXPECTED_ORDER)
enum { EXPECTED_ORDER_IS_SET = 1 };
#else
enum { EXPECTED_ORDER_IS_SET = 0 };
#endif

#if LIBSTACKTRAIL_IS(DOS_PATHS) == LIBSTACKTRAIL_TEST_EXPECTED_DOS_PATHS
enum { DOS_PATHS_MATCH = 1 };
#else
enum { DOS_PATHS_MATCH = 0 };
#endif

#if LIBSTACKTRAIL_IS(OS_FREEBSD) == LIBSTACKTRAIL_TEST_EXPECTED_FREEBSD &&     \
    LIBSTACKTRAIL_IS(OS_DRAGONFLY) == LIBSTACKTRAIL_TEST_EXPECTED_DRAGONFLY && \
    LIBSTACKTRAIL_IS(OS_NETBSD) == LIBSTACKTRAIL_TEST_EXPECTED_NETBSD &&       \
    LIBSTACKTRAIL_IS(OS_OPENBSD) == LIBSTACKTRAIL_TEST_EXPECTED_OPENBSD
enum { BSD_MATCHES = 1 };
#else
enum { BSD_MATCHES = 0 };
#endif

int main(void) {
  // What is tested: the platform configuration header reports what CMake
  //   found out about the target of this build.
  // Success criteria: the flag of CMake's byte order is 1 and the other one
  //   0, DOS_PATHS is 1 on Windows and Cygwin only, and at most one
  //   processor flag is 1. Each BSD flag agrees with the target system.
  // Why it matters: the flags choose how debug information is decompressed
  //   and how file names are joined. A wrong one gives wrong file names, or
  //   garbage, without a message.
  const int orders =
      LIBSTACKTRAIL_IS(ORDER_LITTLE) + LIBSTACKTRAIL_IS(ORDER_BIG);
  const int processors =
      LIBSTACKTRAIL_IS(CPU_X86_64) + LIBSTACKTRAIL_IS(CPU_X86) +
      LIBSTACKTRAIL_IS(CPU_ARM64) + LIBSTACKTRAIL_IS(CPU_ARM) +
      LIBSTACKTRAIL_IS(CPU_PPC64) + LIBSTACKTRAIL_IS(CPU_PPC);
  return BSD_MATCHES && EXPECTED_ORDER_IS_SET && DOS_PATHS_MATCH &&
                 orders == 1 && processors <= 1
             ? 0
             : 1;
}
