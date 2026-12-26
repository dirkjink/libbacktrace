// SPDX-FileCopyrightText: 2018-2026 Free Software Foundation, Inc.
//
// SPDX-License-Identifier: BSD-3-Clause

// Test for libstacktrail library.

#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/testing/instrumented_alloc.h>
#include <libstacktrail/testing/testlib.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static int test_full(void) __attribute__((noinline, unused));
static int full_middle(int outer_line) __attribute__((noinline));
static int full_inner(int outer_line, int middle_line)
    __attribute__((noinline));

static unsigned callback_errors = 0;

static void error_callback_full(void *vdata ATTRIBUTE_UNUSED,
                                const char *msg ATTRIBUTE_UNUSED,
                                int errnum ATTRIBUTE_UNUSED) {
  if (at_fail_alloc_p()) {
    set_fail_at_alloc(0);
    return;
  }

  callback_errors++;
}

static int callback_full(void *vdata ATTRIBUTE_UNUSED,
                         uintptr_t pc ATTRIBUTE_UNUSED,
                         const char *filename ATTRIBUTE_UNUSED,
                         int lineno ATTRIBUTE_UNUSED,
                         const char *function ATTRIBUTE_UNUSED) {
  return 0;
}

static int test_full(void) { return full_middle(__LINE__) + 1; }

static int full_middle(int outer_line) {
  return full_inner(outer_line, __LINE__) + 2;
}

static int full_inner(int outer_line ATTRIBUTE_UNUSED,
                      int middle_line ATTRIBUTE_UNUSED) {
  int i;

  i = stacktrail_full(state, 0, callback_full, error_callback_full, NULL);

  if (i != 0) {
    fprintf(stderr, "test_full: unexpected return value %d\n", i);
    ++failures;
  }

  if (callback_errors) {
    ++failures;
  }

  return failures;
}

// Run all the tests.

int main(int argc, char **argv) {
  // What is tested: stacktrail_full() when an allocation fails: the
  //   library is linked with an allocator that makes the n-th
  //   allocation fail, n being the argument.
  // Success criteria: the program ends without a crash; without an
  //   argument it reports the number of allocations, which
  //   tools/run_alloc_test.sh reads to make a sample of them fail: each
  //   one up to ten passes in a row, and then in growing steps, because
  //   all of them would take too long. The tests of the readers do so for
  //   every allocation, on small files.
  // Why it matters: backtraces are made when something is wrong
  //   already; out of memory must not turn into a crash or an endless
  //   loop.
  uint64_t fail_at = 0;

  if (argc == 2) {
    fail_at = (uint64_t)atoi(argv[1]);
    set_fail_at_alloc(fail_at);
  }

  state = stacktrail_create_state(argv[0], STACKTRAIL_SUPPORTS_THREADS,
                                  error_callback_full, NULL);
  if (state == NULL) {
    exit(failures ? EXIT_FAILURE : EXIT_SUCCESS);
  }

#if STACKTRAIL_SUPPORTED
  test_full();
#endif

  if (argc == 1) {
    fprintf(stderr, "%llu\n", (long long unsigned)get_nr_allocs());
  }

  exit(failures ? EXIT_FAILURE : EXIT_SUCCESS);
}
