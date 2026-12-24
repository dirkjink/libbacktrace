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

static void ignore_error(void *data ATTRIBUTE_UNUSED,
                         const char *message ATTRIBUTE_UNUSED,
                         int errnum ATTRIBUTE_UNUSED) {}

static int ignore_frame(void *data ATTRIBUTE_UNUSED,
                        uintptr_t pc ATTRIBUTE_UNUSED,
                        const char *filename ATTRIBUTE_UNUSED,
                        int line ATTRIBUTE_UNUSED,
                        const char *function ATTRIBUTE_UNUSED) {
  return 0;
}

static void ignore_symbol(void *data ATTRIBUTE_UNUSED,
                          uintptr_t pc ATTRIBUTE_UNUSED,
                          const char *name ATTRIBUTE_UNUSED,
                          uintptr_t value ATTRIBUTE_UNUSED,
                          uintptr_t size ATTRIBUTE_UNUSED) {}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: a lookup by address with a library that is built for one
  //   object file format, mostly another one than that of this program.
  // Success criteria: the program ends without a crash; an error is
  //   reported through the callback at most.
  // Why it matters: the readers of the other formats are compiled on
  //   every platform this way, and meet a file they cannot read.
  state = backtrace_create_state(argv[0], BACKTRACE_SUPPORTS_THREADS,
                                 error_callback_create, NULL);
  assert(state != NULL);
  (void)backtrace_pcinfo(state, (uintptr_t)main, ignore_frame, ignore_error,
                         NULL);
  (void)backtrace_syminfo(state, (uintptr_t)main, ignore_symbol, ignore_error,
                          NULL);

  exit(failures ? EXIT_FAILURE : EXIT_SUCCESS);
}
