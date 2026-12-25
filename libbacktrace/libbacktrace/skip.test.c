// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libbacktrace/backtrace.h>
#include <libbacktrace/backtrace_supported.h>
#include <libbacktrace/private/config.h>
#include <libbacktrace/private/internal.h>
#include <libbacktrace/testing/instrumented_alloc.h>
#include <libbacktrace/testing/object_file.h>
#include <libbacktrace/testing/testlib.h>

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int on_address(void *data, uintptr_t pc) {
  return lookup_on_frame(data, pc, NULL, 0, NULL);
}

static int on_moredata_frame(void *data, uintptr_t pc, const char *filename,
                             int line, const char *function) {
  const struct backtrace_moredata *more = data;
  return lookup_on_frame(more->backtrace_data, pc, filename, line, function);
}

static void check_skip(struct backtrace_state *flags_state, int flags,
                       int skip) {
  struct lookup result;

  memset(&result, 0, sizeof result);
  (void)backtrace_full(flags_state, skip,
                       (flags & BACKTRACE_FLAG_MOREDATA) != 0
                           ? on_moredata_frame
                           : lookup_on_frame,
                       lookup_on_error, &result);
  if (skip < 1000) {
    check_that("backtrace_full gives frames",
               result.calls > 0 && result.errors == 0);
  } else {
    check_error("backtrace_full without a frame", &result, "no frame");
  }

  memset(&result, 0, sizeof result);
  (void)backtrace_simple(flags_state, skip, on_address, lookup_on_error,
                         &result);
  if (skip < 1000) {
    check_that("backtrace_simple gives frames",
               result.calls > 0 && result.errors == 0);
  } else {
    check_error("backtrace_simple without a frame", &result, "no frame");
  }
}

static void check_print(struct backtrace_state *flags_state) {
  FILE *stream = tmpfile();

  if (stream == NULL) {
    perror("tmpfile");
    exit(EXIT_FAILURE);
  }
  backtrace_print(flags_state, INT_MAX, stream);
  check_that("backtrace_print skips every frame", ftell(stream) == 0);
  (void)fclose(stream);
}

// The number of the errors that failing_fileline() reports.
static int error_number;

static int failing_fileline(
    struct backtrace_state *flags_state ATTRIBUTE_UNUSED,
    uintptr_t pc ATTRIBUTE_UNUSED,
    backtrace_full_callback callback ATTRIBUTE_UNUSED,
    backtrace_error_callback error_callback, void *data) {
  error_callback(data, "no line", error_number);
  return 0;
}

// The errors of a backtrace with SKIP in which no frame has a line.
static __attribute__((noinline)) int count_errors(
    struct backtrace_state *flags_state, int skip) {
  struct lookup result;

  memset(&result, 0, sizeof result);
  (void)backtrace_full(flags_state, skip, lookup_on_frame, lookup_on_error,
                       &result);
  check_that("no frame without a line", result.calls == 0);
  return result.errors;
}

// -1 stands for a frame without debug information, which counts as a frame;
// another number for an error, which nobody asked to skip.
static void check_errors(int flags) {
  struct backtrace_state *const flags_state =
      backtrace_create_state(NULL, flags, error_callback_create, NULL);
  int all;
  int skipped;

  if (flags_state == NULL) {
    check_that("create a state", 0);
    return;
  }
  flags_state->fileline_fn = failing_fileline;
  error_number = -1;
  all = count_errors(flags_state, 0);
  skipped = count_errors(flags_state, 1);
  check_that("a frame without debug information is skipped",
             all > 1 && skipped == all - 1);
  error_number = 5;
  all = count_errors(flags_state, 0);
  skipped = count_errors(flags_state, 1);
  check_that("an error is not skipped", all > 1 && skipped == all);
}

#ifdef LIBBACKTRACE_TEST_FAILING_ALLOC

// The frames of a backtrace with SKIP while no memory can be allocated.
static __attribute__((noinline)) int count_addresses(
    struct backtrace_state *flags_state, int flags, int skip) {
  struct lookup result;

  memset(&result, 0, sizeof result);
  set_fail_at_alloc(get_nr_allocs() + 1);
  (void)backtrace_full(flags_state, skip,
                       (flags & BACKTRACE_FLAG_MOREDATA) != 0
                           ? on_moredata_frame
                           : lookup_on_frame,
                       lookup_on_error, &result);
  set_fail_at_alloc(0);
  check_that("frames have no name and no line without memory",
             result.errors == 0 && result.frames[0].function[0] == '\0' &&
                 result.frames[0].line == 0);
  return result.calls;
}

static void check_no_memory(const char *path, int flags) {
  struct backtrace_state *const flags_state =
      backtrace_create_state(path, flags, error_callback_create, NULL);
  const int all = count_addresses(flags_state, flags, 0);

  check_that("frames are skipped without memory",
             all > 1 && count_addresses(flags_state, flags, 1) == all - 1);
}

#endif  // defined(LIBBACKTRACE_TEST_FAILING_ALLOC)

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: a negative and a very large number of frames to skip,
  //   with every flag of the state; and frames without debug information and
  //   with an error among those to skip. In the variant "alloc" also without
  //   any memory to allocate.
  // Success criteria: with -1 there are frames; if more frames are skipped
  //   than there are, one error says so, and backtrace_print() prints none.
  //   A frame without debug information is skipped like any other; an error is
  //   reported although the frame is to be skipped. Without memory there are
  //   the same frames, with their addresses only.
  // Why it matters: the functions promise to call at least one of the
  //   callbacks; a caller that waits for one must not wait for ever.
#if BACKTRACE_SUPPORTED
  static const int skips[] = {-1, 0, 1000, INT_MAX - 1, INT_MAX};

  for (int flags = 0; flags <= TEST_FLAGS_MAX; ++flags) {
    struct backtrace_state *const flags_state =
        backtrace_create_state(argv[0], flags, error_callback_create, NULL);

    for (size_t i = 0; i < sizeof skips / sizeof skips[0]; ++i) {
      check_skip(flags_state, flags, skips[i]);
    }
    check_print(flags_state);
    check_errors(flags);
#  ifdef LIBBACKTRACE_TEST_FAILING_ALLOC
    check_no_memory(argv[0], flags);
#  endif
  }
#else
  (void)argv;
  (void)check_skip;
  (void)check_print;
  (void)check_errors;
#endif
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
