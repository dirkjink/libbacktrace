// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/testing/testlib.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

// More than the 4096 frames after which unwindtrail ends a walk.
enum { SHORT = 100, LONG = 5000 };

struct result {
  int frames;
  int stop_after;
  int errors;
  int is_incomplete;
};

static int count_frame(struct result *result) {
  ++result->frames;
  return result->frames == result->stop_after;
}

static int on_full(void *data, uintptr_t pc ATTRIBUTE_UNUSED,
                   const char *filename ATTRIBUTE_UNUSED,
                   int lineno ATTRIBUTE_UNUSED,
                   const char *function ATTRIBUTE_UNUSED) {
  return count_frame((struct result *)data);
}

static int on_simple(void *data, uintptr_t pc ATTRIBUTE_UNUSED) {
  return count_frame((struct result *)data);
}

static void on_error(void *data, const char *msg, int errnum) {
  struct result *result = (struct result *)data;

  // Frames without debug information are not what this test is about.
  if (errnum == -1) {
    return;
  }
  ++result->errors;
  if (strcmp(msg, "the backtrace is incomplete") == 0) {
    result->is_incomplete = 1;
  } else {
    fprintf(stderr, "%s (%d)\n", msg, errnum);
  }
}

static int trace(int depth, int is_full, struct result *result)
    __attribute__((noinline)) ATTRIBUTE_NOCLONE ATTRIBUTE_NOIPA;

// NOLINTNEXTLINE(misc-no-recursion): a deep stack is what the test needs.
static int trace(int depth, int is_full, struct result *result) {
  volatile int returned;

  if (depth > 0) {
    returned = trace(depth - 1, is_full, result);
  } else if (is_full) {
    returned = stacktrail_full(state, 0, on_full, on_error, result);
  } else {
    returned = stacktrail_simple(state, 0, on_simple, on_error, result);
  }
  // Not a tail call, which would leave no frame.
  return returned;
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: stacktrail_full() and stacktrail_simple() on a stack with
  //   more frames than unwindtrail walks, on a short one, and on a long one
  //   where the callback stops early.
  // Success criteria: a trace that is cut off reports "the backtrace is
  //   incomplete" once, after its frames. A complete one has all frames and no
  //   error, and neither has one that the callback stopped.
  // Why it matters: a stack overflow is a common crash. A trace without its
  //   outermost functions must not look like a complete one.
  state = stacktrail_create_state(argv[0], STACKTRAIL_SUPPORTS_THREADS,
                                  error_callback_create, NULL);
  for (int is_full = 0; is_full < 2; ++is_full) {
    struct result complete = {0};
    struct result deep = {0};
    struct result stopped = {.stop_after = 10};

    (void)trace(SHORT, is_full, &complete);
    check_that("short stack", complete.frames > SHORT && complete.errors == 0);

    (void)trace(LONG, is_full, &deep);
#ifdef HAVE_UNWINDTRAIL
    check_that("long stack", deep.frames > SHORT && deep.frames < LONG &&
                                 deep.errors == 1 && deep.is_incomplete);
#else
    check_that("long stack", deep.frames > LONG && deep.errors == 0);
#endif

    check_that("stopped by the callback", trace(LONG, is_full, &stopped) == 1 &&
                                              stopped.frames == 10 &&
                                              stopped.errors == 0);
  }
  return failures != 0;
}
