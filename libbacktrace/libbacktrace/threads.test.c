// SPDX-FileCopyrightText: 2017-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Test for libbacktrace library.

// Test using the libbacktrace library from multiple threads.

#include <libbacktrace/backtrace.h>
#include <libbacktrace/backtrace_supported.h>
#include <libbacktrace/private/config.h>
#include <libbacktrace/private/filenames.h>
#include <libbacktrace/private/internal.h>
#include <libbacktrace/testing/testlib.h>

#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int f2(int f1line) __attribute__((noinline)) ATTRIBUTE_NOIPA;
static int f3(int f1line, int f2line) __attribute__((noinline)) ATTRIBUTE_NOIPA;

// Test that a simple backtrace works.  This is called via
// pthread_create.  It returns the number of failures, as void *.

static void *test1_thread(void *arg ATTRIBUTE_UNUSED) {
  // Returning a value here and elsewhere avoids a tailcall which
  // would mess up the backtrace.
  return (void *)(uintptr_t)(f2(__LINE__) - 2);
}

static int f2(int f1line) { return f3(f1line, __LINE__) + 2; }

static int f3(int f1line, int f2line) {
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

  check("test1", 0, all, f3line, "f3", "threads.test.c", &data.failed);
  check("test1", 1, all, f2line, "f2", "threads.test.c", &data.failed);
  check("test1", 2, all, f1line, "test1_thread", "threads.test.c",
        &data.failed);

  return data.failed;
}

// Run the test with 10 threads simultaneously.

#define THREAD_COUNT 10

static void test1(void) __attribute__((unused));

static void test1(void) {
  pthread_t atid[THREAD_COUNT];
  int i;
  int errnum;
  int this_fail;
  void *ret;

  for (i = 0; i < THREAD_COUNT; i++) {
    errnum = pthread_create(&atid[i], NULL, test1_thread, NULL);
    if (errnum != 0) {
      fprintf(stderr, "pthread_create %d: %s\n", i, strerror(errnum));
      exit(EXIT_FAILURE);
    }
  }

  this_fail = 0;
  for (i = 0; i < THREAD_COUNT; i++) {
    errnum = pthread_join(atid[i], &ret);
    if (errnum != 0) {
      fprintf(stderr, "pthread_join %d: %s\n", i, strerror(errnum));
      exit(EXIT_FAILURE);
    }
    this_fail += (int)(uintptr_t)ret;
  }

  printf("%s: threaded backtrace_full noinline\n",
         this_fail > 0 ? "FAIL" : "PASS");

  failures += this_fail;
}

// Test that a state stays in use if one of the threads that initialized it at
// the same time has failed, for example for lack of file descriptors.

static void test_failed_thread(void) __attribute__((unused));

static void test_failed_thread(void) {
  struct backtrace_state *thread_state = state;
  int failed;

  // What the failing thread leaves behind.
  thread_state->fileline_initialization_failed = 1;
  failed = (int)(uintptr_t)test1_thread(NULL);
  thread_state->fileline_initialization_failed = 0;

  printf("%s: backtrace_full after a failure in another thread\n",
         failed ? "FAIL" : "PASS");
  failures += failed;
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: backtrace_full() called by many threads at once
  //   with one state that was created with the flag THREADED; and with a
  //   state that one thread could not initialize, but another one could.
  // Success criteria: each thread gets the right file, line and
  //   function in every frame.
  // Why it matters: the first calls all read the debug information; a
  //   race there would give wrong frames or a crash, and only
  //   sometimes.
  state = backtrace_create_state(argv[0], BACKTRACE_SUPPORTS_THREADS,
                                 error_callback_create, NULL);

#if BACKTRACE_SUPPORTED
#  if BACKTRACE_SUPPORTS_THREADS
  test1();
  test_failed_thread();
#  endif
#endif

  exit(failures ? EXIT_FAILURE : EXIT_SUCCESS);
}
