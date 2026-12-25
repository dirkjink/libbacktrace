// SPDX-FileCopyrightText: 2017-2026 Free Software Foundation, Inc.
//
// SPDX-License-Identifier: BSD-3-Clause

// Test for libbacktrace storage allocation stress handling.

#include <libbacktrace/backtrace.h>
#include <libbacktrace/backtrace_supported.h>
#include <libbacktrace/private/config.h>
#include <libbacktrace/private/internal.h>
#include <libbacktrace/testing/testlib.h>

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

static int test1(void)
    __attribute__((noinline,
                   unused)) ATTRIBUTE_NOCLONE ATTRIBUTE_OPTNONE ATTRIBUTE_NOIPA;
extern int f2(int) ATTRIBUTE_NOIPA;
extern int f3(int f1line, int f2line) ATTRIBUTE_NOIPA;

static int test1(void) {
  // Returning a value here and elsewhere avoids a tailcall which
  // would mess up the backtrace.
  return f2(__LINE__) + 1;
}

int f3(int f1line, int f2line) {
  struct info all[20] = {0};
  struct bdata data;
  int f3line;
  int i;

  data.all = &all[0];
  data.index = 0;
  data.max = 20;
  data.failed = 0;

  f3line = __LINE__ + 1;
  i = backtrace_full(state, 0, callback_one, error_callback_one, &data);

  if (i != 0) {
    fprintf(stderr, "test1: unexpected return value %d\n", i);
    data.failed = 1;
  }

  if (data.index < 3) {
    fprintf(stderr, "test1: not enough frames; got %zu, expected at least 3\n",
            data.index);
    data.failed = 1;
  }

  check("test1", 0, all, f3line, "f3", "fileline.test.c", &data.failed);
  check("test1", 1, all, f2line, "f2", "fileline_other_directory.c",
        &data.failed);
  check("test1", 2, all, f1line, "test1", "fileline.test.c", &data.failed);

  printf("%s: backtrace_full alloc stress\n", data.failed ? "FAIL" : "PASS");

  if (data.failed) {
    ++failures;
  }

  return failures;
}

int main(int argc ATTRIBUTE_UNUSED, char **argv ATTRIBUTE_UNUSED) {
  // What is tested: a backtrace through a source file in another
  //   directory while the allocator is locked.
  // Success criteria: each frame has the right file, line and function,
  //   although no freed memory can be used again.
  // Why it matters: in a program with several threads the lock is often
  //   taken; the library then allocates new memory each time.
  state = backtrace_create_state(argv[0], BACKTRACE_SUPPORTS_THREADS,
                                 error_callback_create, NULL);

  // Grab the storage allocation lock prior to doing anything interesting.
  // The intent here is to insure that the backtrace_alloc code is forced
  // to always call mmap() for new memory as opposed to reusing previously
  // allocated memory from the free list. Doing things this way helps
  // simulate what you might see in a multithreaded program in which there
  // are racing calls to the allocator.
  struct backtrace_state *state_internal = (struct backtrace_state *)state;
  state_internal->lock_alloc = 1;

  // Kick off the test
  test1();

  exit(failures > 0 ? EXIT_FAILURE : EXIT_SUCCESS);
}
