// SPDX-FileCopyrightText: 2017-2026 Free Software Foundation, Inc.
//
// SPDX-License-Identifier: BSD-3-Clause

// Test for libstacktrail storage allocation stress handling.

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/testing/testlib.h>

#include <stdio.h>
#include <stdlib.h>

static int test_full(void)
    __attribute__((noinline,
                   unused)) ATTRIBUTE_NOCLONE ATTRIBUTE_OPTNONE ATTRIBUTE_NOIPA;
extern int full_middle(int) ATTRIBUTE_NOIPA;
extern int full_inner(int outer_line, int middle_line) ATTRIBUTE_NOIPA;

static int test_full(void) {
  // Returning a value here and elsewhere avoids a tailcall which
  // would mess up the backtrace.
  return full_middle(__LINE__) + 1;
}

int full_inner(int outer_line, int middle_line) {
  struct info all[20] = {0};
  struct bdata data;
  int inner_line;
  int i;

  data.all = &all[0];
  data.index = 0;
  data.max = 20;
  data.failed = 0;

  inner_line = __LINE__ + 1;
  i = stacktrail_full(state, 0, callback_one, error_callback_one, &data);

  if (i != 0) {
    fprintf(stderr, "test_full: unexpected return value %d\n", i);
    data.failed = 1;
  }

  if (data.index < 3) {
    fprintf(stderr,
            "test_full: not enough frames; got %zu, expected at least 3\n",
            data.index);
    data.failed = 1;
  }

  check("test_full", 0, all, inner_line, "full_inner", "fileline.test.c",
        &data.failed);
  check("test_full", 1, all, middle_line, "full_middle",
        "fileline_other_directory.c", &data.failed);
  check("test_full", 2, all, outer_line, "test_full", "fileline.test.c",
        &data.failed);

  check_that("stacktrail_full alloc stress", !data.failed);

  return failures;
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: a backtrace through a source file in another
  //   directory while the allocator is locked.
  // Success criteria: each frame has the right file, line and function,
  //   although no freed memory can be used again.
  // Why it matters: in a program with several threads the lock is often
  //   taken; the library then allocates new memory each time.
  state = stacktrail_create_state(argv[0], STACKTRAIL_SUPPORTS_THREADS,
                                  error_callback_create, NULL);

  // Grab the storage allocation lock prior to doing anything interesting.
  // The intent here is to insure that the stacktrail_alloc code is forced
  // to always call mmap() for new memory as opposed to reusing previously
  // allocated memory from the free list. Doing things this way helps
  // simulate what you might see in a multithreaded program in which there
  // are racing calls to the allocator.
  struct stacktrail_state *state_internal = (struct stacktrail_state *)state;
  state_internal->lock_alloc = 1;

  // Kick off the test
  test_full();

  exit(failures > 0 ? EXIT_FAILURE : EXIT_SUCCESS);
}
