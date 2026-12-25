// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libbacktrace/backtrace.h>
#include <libbacktrace/backtrace_supported.h>
#include <libbacktrace/private/config.h>
#include <libbacktrace/private/internal.h>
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

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: a negative and a very large number of frames to skip,
  //   with every flag of the state.
  // Success criteria: with -1 there are frames; if more frames are skipped
  //   than there are, one error says so, and backtrace_print() prints none.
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
  }
#else
  (void)argv;
  (void)check_skip;
  (void)check_print;
#endif
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
