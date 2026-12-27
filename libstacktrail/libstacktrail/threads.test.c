// SPDX-FileCopyrightText: 2017-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Test for libstacktrail library.

// Test using the libstacktrail library from multiple threads.

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/testing/testlib.h>

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int threads_middle(int outer_line)
    __attribute__((noinline)) ATTRIBUTE_NOIPA;
static int threads_inner(int outer_line, int middle_line)
    __attribute__((noinline)) ATTRIBUTE_NOIPA;

// Lets the threads of a round go on together, so that their first calls
// overlap.  macOS has no pthread_barrier_t.

struct gate {
  pthread_mutex_t mutex;
  pthread_cond_t open;
  int missing;  // Threads that have not arrived yet.
};

static void pass_gate(struct gate *gate) {
  (void)pthread_mutex_lock(&gate->mutex);
  if (--gate->missing == 0) {
    (void)pthread_cond_broadcast(&gate->open);
  }
  while (gate->missing > 0) {
    (void)pthread_cond_wait(&gate->open, &gate->mutex);
  }
  (void)pthread_mutex_unlock(&gate->mutex);
}

// Test that a simple backtrace works.  This is called via
// pthread_create.  It returns the number of failures, as void *.

static void *stacktrail_in_thread(void *arg) {
  if (arg != NULL) {
    pass_gate((struct gate *)arg);
  }
  // Returning a value here and elsewhere avoids a tailcall which
  // would mess up the backtrace.
  return (void *)(uintptr_t)(threads_middle(__LINE__) - 2);
}

static int threads_middle(int outer_line) {
  return threads_inner(outer_line, __LINE__) + 2;
}

static int threads_inner(int outer_line, int middle_line) {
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
    fprintf(stderr, "test_threads: unexpected return value %d\n", i);
    data.failed = 1;
  }

  if (data.index < 3) {
    fprintf(stderr,
            "test_threads: not enough frames; got %zu, expected at least 3\n",
            data.index);
    data.failed = 1;
  }

  check("test_threads", 0, all, inner_line, "threads_inner", "threads.test.c",
        &data.failed);
  check("test_threads", 1, all, middle_line, "threads_middle", "threads.test.c",
        &data.failed);
  check("test_threads", 2, all, outer_line, "stacktrail_in_thread",
        "threads.test.c", &data.failed);

  return data.failed;
}

// Run the test with 10 threads simultaneously.  Only the first calls with a
// state read the debug information, so each round has a new one.

#define THREAD_COUNT 10
#define ROUND_COUNT 3

static int run_threads(void) {
  pthread_t atid[THREAD_COUNT];
  struct gate gate = {PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER,
                      THREAD_COUNT};
  int i;
  int errnum;
  int this_fail;
  void *ret;

  for (i = 0; i < THREAD_COUNT; i++) {
    errnum = pthread_create(&atid[i], NULL, stacktrail_in_thread, &gate);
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
  return this_fail;
}

static void test_threads(const char *program) __attribute__((unused));

static void test_threads(const char *program) {
  int this_fail = 0;

  for (int round = 0; round < ROUND_COUNT; ++round) {
    state = stacktrail_create_state(program, STACKTRAIL_SUPPORTS_THREADS,
                                    error_callback_create, NULL);
    this_fail += run_threads();
  }

  check_that("threaded stacktrail_full noinline", this_fail == 0);
}

// Test that a state stays in use if one of the threads that initialized it at
// the same time has failed, for example for lack of file descriptors.

static void test_failed_thread(void) __attribute__((unused));

static void test_failed_thread(void) {
  struct stacktrail_state *thread_state = state;
  int failed;

  // What the failing thread leaves behind.
  thread_state->fileline_initialization_failed = 1;
  failed = (int)(uintptr_t)stacktrail_in_thread(NULL);
  thread_state->fileline_initialization_failed = 0;

  check_that("stacktrail_full after a failure in another thread", !failed);
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: stacktrail_full() called by many threads at once
  //   with one new state that was created with the flag THREADED, in several
  //   rounds; and with a state that one thread could not initialize, but
  //   another one could.
  // Success criteria: each thread gets the right file, line and
  //   function in every frame.
  // Why it matters: the first calls all read the debug information; a
  //   race there would give wrong frames or a crash, and only
  //   sometimes.
  state = stacktrail_create_state(argv[0], STACKTRAIL_SUPPORTS_THREADS,
                                  error_callback_create, NULL);

#if STACKTRAIL_SUPPORTED
#  if STACKTRAIL_SUPPORTS_THREADS
  test_threads(argv[0]);
  test_failed_thread();
#  endif
#endif

  exit(failures ? EXIT_FAILURE : EXIT_SUCCESS);
}
