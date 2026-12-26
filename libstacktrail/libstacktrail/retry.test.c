// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/testing/failing_mmap.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// More memory than the lines and functions of this file take. With link-time
// optimization, those of the whole program are in one unit, about 1 MiB.
enum { BLOCK = 1 << 23 };

// How far a lookup has got.
enum progress { NOTHING, LINES, EVERYTHING };

static inline __attribute__((always_inline)) void inlined(
    struct stacktrail_state *test_state, struct lookup *result) {
  if (stacktrail_full(test_state, 0, lookup_on_frame, lookup_on_error,
                      result) != 0) {
    check_that("no frame ends the backtrace", 0);
  }
}

// A backtrace whose first function is in the debug information only.
static __attribute__((noinline)) struct lookup trace(
    struct stacktrail_state *test_state) {
  struct lookup result;

  memset(&result, 0, sizeof result);
  inlined(test_state, &result);
  return result;
}

static enum progress progress_of(const struct lookup *result) {
  if (result->calls < 2 || result->frames[0].line == 0) {
    return NOTHING;
  }
  return strcmp(result->frames[0].function, "inlined") == 0 &&
                 strcmp(result->frames[1].function, "trace") == 0 &&
                 result->frames[1].line > 0
             ? EVERYTHING
             : LINES;
}

// A state that has read the program, but no line of this file, and that has
// SIZE bytes for that.
static struct stacktrail_state *state_with_memory(const char *program,
                                                  int flags, size_t size) {
  struct stacktrail_state *const test_state =
      stacktrail_create_state(program, flags, error_callback_create, NULL);
  struct lookup result;
  void *block;

  if (test_state == NULL) {
    exit(EXIT_FAILURE);
  }
  memset(&result, 0, sizeof result);
  (void)stacktrail_syminfo(test_state, (uintptr_t)trace, lookup_on_symbol,
                           lookup_on_error, &result);
  block = stacktrail_alloc(test_state, BLOCK, error_callback_create, NULL);
  if (result.calls != 1 || block == NULL) {
    exit(EXIT_FAILURE);
  }
  set_mmap_fails(1);
  // Also what the state has kept.
  for (size_t request = BLOCK; request >= 8; request /= 2) {
    while (stacktrail_alloc(test_state, request, NULL, NULL) != NULL) {
    }
  }
  stacktrail_free(test_state, block, size, NULL, NULL);
  return test_state;
}

static void test_retry(const char *program, int flags) {
  int reached[EVERYTHING + 1] = {0};
  int is_reported = 1;
  int is_kept = 1;
  int is_read_again = 1;

  for (size_t size = 0; !reached[EVERYTHING] && size < BLOCK;
       size += (size / 8) + 512) {
    // Never whole pages: the state would give them back to the system.
    struct stacktrail_state *const test_state =
        state_with_memory(program, flags, (size / 16 * 16) + 8);
    struct lookup result = trace(test_state);
    const enum progress progress = progress_of(&result);

    reached[progress] = 1;
    if (progress != EVERYTHING) {
      is_reported &=
          result.errors > 0 && strcmp(result.message, failing_mmap_name()) == 0;
    }
    // Still without memory: what is there stays.
    result = trace(test_state);
    is_kept &= progress_of(&result) >= progress;
    set_mmap_fails(0);

    result = trace(test_state);
    is_read_again &= progress_of(&result) == EVERYTHING && result.errors == 0;
    result = trace(test_state);
    is_read_again &= progress_of(&result) == EVERYTHING && result.errors == 0;
  }
  check_that("some states had no memory for the lines", reached[NOTHING]);
  check_that("some states had enough memory", reached[EVERYTHING]);
  check_that("the lack of memory is reported", is_reported);
  check_that("another lookup without memory loses nothing", is_kept);
  check_that("with memory, everything is read", is_read_again);
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: the first lookup of a line in this file, by states that
  //   have from no memory to enough of it for the lines and functions; then the
  //   same lookup, again without memory and with memory. For a state with
  //   threads and one without.
  // Success criteria: the lack of memory is reported, and a lookup without
  //   memory loses nothing that an earlier one has found; as soon as there is
  //   memory, the backtrace has the inlined function and all lines, without an
  //   error. Some states have too little memory, and some enough.
  // Why it matters: a short lack of memory would otherwise take the lines of a
  //   source file away for the rest of the program.
  static const int flags[] = {0, STACKTRAIL_FLAG_THREADED};

  for (size_t i = 0; i < sizeof flags / sizeof flags[0]; ++i) {
    if (flags[i] == 0 || STACKTRAIL_SUPPORTS_THREADS) {
      test_retry(argv[0], flags[i]);
    }
  }
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
