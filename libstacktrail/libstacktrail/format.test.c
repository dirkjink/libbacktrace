// SPDX-FileCopyrightText: 2018-2026 Free Software Foundation, Inc.
//
// SPDX-License-Identifier: BSD-3-Clause

// Test for libstacktrail library.

// This program tests the externally visible interfaces of the
// libstacktrail library.

#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/testing/testlib.h>

#include <assert.h>
#include <stdint.h>
#include <stdlib.h>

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
  state = stacktrail_create_state(argv[0], STACKTRAIL_SUPPORTS_THREADS,
                                  error_callback_create, NULL);
  assert(state != NULL);
  (void)stacktrail_pcinfo(state, (uintptr_t)main, ignore_frame, ignore_error,
                          NULL);
  (void)stacktrail_syminfo(state, (uintptr_t)main, ignore_symbol, ignore_error,
                           NULL);

  exit(failures ? EXIT_FAILURE : EXIT_SUCCESS);
}
