// SPDX-FileCopyrightText: 2018-2026 Free Software Foundation, Inc.
//
// SPDX-License-Identifier: BSD-3-Clause

// Test for libbacktrace library.

// This program tests the externally visible interfaces of the
// libbacktrace library.

#include <libbacktrace/backtrace.h>
#include <libbacktrace/backtrace_supported.h>
#include <libbacktrace/private/filenames.h>
#include <libbacktrace/testing/testlib.h>

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: backtrace_create_state() of a library that is built
  //   for another object file format than the one of this program.
  // Success criteria: the program ends without a crash; an error is
  //   reported through the callback at most.
  // Why it matters: the readers of the other formats are compiled on
  //   every platform this way, and meet a file they cannot read.
  state = backtrace_create_state(argv[0], BACKTRACE_SUPPORTS_THREADS,
                                 error_callback_create, NULL);

  exit(failures ? EXIT_FAILURE : EXIT_SUCCESS);
}
