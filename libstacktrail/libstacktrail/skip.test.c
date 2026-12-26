// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/testing/instrumented_alloc.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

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
  const struct stacktrail_moredata *more = data;
  return lookup_on_frame(more->stacktrail_data, pc, filename, line, function);
}

static void check_skip(struct stacktrail_state *flags_state, int flags,
                       int skip) {
  struct lookup result;

  memset(&result, 0, sizeof result);
  (void)stacktrail_full(flags_state, skip,
                        (flags & STACKTRAIL_FLAG_MOREDATA) != 0
                            ? on_moredata_frame
                            : lookup_on_frame,
                        lookup_on_error, &result);
  if (skip < 1000) {
    check_that("stacktrail_full gives frames",
               result.calls > 0 && result.errors == 0);
  } else {
    check_error("stacktrail_full without a frame", &result, "no frame");
  }

  memset(&result, 0, sizeof result);
  (void)stacktrail_simple(flags_state, skip, on_address, lookup_on_error,
                          &result);
  if (skip < 1000) {
    check_that("stacktrail_simple gives frames",
               result.calls > 0 && result.errors == 0);
  } else {
    check_error("stacktrail_simple without a frame", &result, "no frame");
  }
}

// The addresses of a stack.
struct addresses {
  int count;
  uintptr_t pcs[64];
};

static int on_stack_address(void *data, uintptr_t pc) {
  struct addresses *addresses = data;

  if (addresses->count < 64) {
    addresses->pcs[addresses->count] = pc;
    ++addresses->count;
  }
  return 0;
}

// Every backtrace starts at the same call, so the stack is the same, too.
static __attribute__((noinline)) void collect(
    struct stacktrail_state *flags_state, int skip,
    struct addresses *addresses) {
  addresses->count = 0;
  // Something to do after the call: a call at the end would become a jump, and
  // this function would not be on the stack.
  if (stacktrail_simple(flags_state, skip, on_stack_address,
                        error_callback_create, addresses) != 0) {
    check_that("no address ends the backtrace", 0);
  }
}

// Collect the stack with 0 to 3 frames to skip, DEPTH calls further down. The
// stack below main() is not equally deep on every system.
static __attribute__((noinline)) void collect_all(
    struct stacktrail_state *flags_state, struct addresses *stacks,
    volatile int depth) {
  if (depth > 0) {
    collect_all(flags_state, stacks, depth - 1);
    // As above.
    depth = 0;
    return;
  }
  // With volatile, the loop keeps a single call of collect().
  for (volatile int skip = 0; skip < 4; ++skip) {
    collect(flags_state, skip, &stacks[skip]);
  }
}

static void check_simple_skip(struct stacktrail_state *flags_state, int flags) {
  static struct addresses stacks[4];
  struct lookup result;

  collect_all(flags_state, stacks, 3);
  check_that("the stack has a few frames", stacks[0].count > 3);
  memset(&result, 0, sizeof result);
  (void)stacktrail_pcinfo(flags_state, stacks[0].pcs[0],
                          (flags & STACKTRAIL_FLAG_MOREDATA) != 0
                              ? on_moredata_frame
                              : lookup_on_frame,
                          lookup_on_error, &result);
  check_that(
      "the first frame is the caller of stacktrail_simple",
      result.calls == 1 && strcmp(result.frames[0].function, "collect") == 0);
  for (int skip = 1; skip < 4 && skip < stacks[0].count; ++skip) {
    // Of a deep stack, only the first part is there.
    const int count = stacks[0].count - skip;

    check_that("stacktrail_simple skips exactly as many frames",
               stacks[skip].count >= count &&
                   (stacks[0].count == 64 || stacks[skip].count == count) &&
                   memcmp(stacks[skip].pcs, stacks[0].pcs + skip,
                          (size_t)count * sizeof(uintptr_t)) == 0);
  }
}

static void check_print(struct stacktrail_state *flags_state) {
  FILE *stream = tmpfile();

  if (stream == NULL) {
    perror("tmpfile");
    exit(EXIT_FAILURE);
  }
  stacktrail_print(flags_state, INT_MAX, stream);
  check_that("stacktrail_print skips every frame", ftell(stream) == 0);
  (void)fclose(stream);
}

// The number of the errors that failing_fileline() reports.
static int error_number;

static int failing_fileline(
    struct stacktrail_state *flags_state ATTRIBUTE_UNUSED,
    uintptr_t pc ATTRIBUTE_UNUSED,
    stacktrail_full_callback callback ATTRIBUTE_UNUSED,
    stacktrail_error_callback error_callback, void *data) {
  error_callback(data, "no line", error_number);
  return 0;
}

// The first error of a program with a unit that cannot be read, and the frame.
static int partly_failing_fileline(struct stacktrail_state *flags_state,
                                   uintptr_t pc,
                                   stacktrail_full_callback callback,
                                   stacktrail_error_callback error_callback,
                                   void *data) {
  error_callback(data, "unrecognized DWARF version", -1);
  return stacktrail_report_frame(flags_state, callback, data, pc, "file.c", 1,
                                 "function", 0, 0);
}

// The errors of a backtrace with SKIP in which no frame has a line.
static __attribute__((noinline)) int count_errors(
    struct stacktrail_state *flags_state, int skip) {
  struct lookup result;

  memset(&result, 0, sizeof result);
  (void)stacktrail_full(flags_state, skip, lookup_on_frame, lookup_on_error,
                        &result);
  check_that("no frame without a line", result.calls == 0);
  return result.errors;
}

// The frames of a backtrace with SKIP, DEPTH calls further down: some systems
// have no frame below main().
static __attribute__((noinline)) int count_frames(
    struct stacktrail_state *flags_state, int flags, int skip,
    volatile int depth) {
  struct lookup result;

  if (depth > 0) {
    const int calls = count_frames(flags_state, flags, skip, depth - 1);
    // As in collect_all().
    depth = 0;
    return calls;
  }
  memset(&result, 0, sizeof result);
  (void)stacktrail_full(flags_state, skip,
                        (flags & STACKTRAIL_FLAG_MOREDATA) != 0
                            ? on_moredata_frame
                            : lookup_on_frame,
                        lookup_on_error, &result);
  return result.calls;
}

// -1 stands for a frame without debug information, which counts as a frame;
// another number for an error, which nobody asked to skip.
static void check_errors(int flags) {
  struct stacktrail_state *const flags_state =
      stacktrail_create_state(NULL, flags, error_callback_create, NULL);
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

  // A part of the debug information cannot be read: the frame counts, and not
  // the error.
  flags_state->fileline_fn = partly_failing_fileline;
  all = count_frames(flags_state, flags, 0, 3);
  check_that("the stack has frames to skip", all > 2);
  for (int skip = 1; skip <= 2; ++skip) {
    check_that("an error before a frame does not count as another frame",
               count_frames(flags_state, flags, skip, 3) == all - skip);
  }
}

#ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC

// The frames of a backtrace with SKIP while no memory can be allocated.
static __attribute__((noinline)) int count_addresses(
    struct stacktrail_state *flags_state, int flags, int skip) {
  struct lookup result;

  memset(&result, 0, sizeof result);
  set_fail_at_alloc(get_nr_allocs() + 1);
  (void)stacktrail_full(flags_state, skip,
                        (flags & STACKTRAIL_FLAG_MOREDATA) != 0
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
  struct stacktrail_state *const flags_state =
      stacktrail_create_state(path, flags, error_callback_create, NULL);
  const int all = count_addresses(flags_state, flags, 0);

  check_that("frames are skipped without memory",
             all > 1 && count_addresses(flags_state, flags, 1) == all - 1);
}

#endif  // defined(LIBSTACKTRAIL_TEST_FAILING_ALLOC)

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: a negative and a very large number of frames to skip,
  //   with every flag of the state; and frames without debug information and
  //   with an error among those to skip. In the variant "alloc" also without
  //   any memory to allocate.
  // Success criteria: with -1 there are frames, whichever they are; with 0 the
  //   first one is the caller, and with 1 to 3 the stack is the same without
  //   its first frames;
  //   if more frames are skipped than there are, one error says so, and
  //   stacktrail_print() prints none. A frame without debug information is
  //   skipped like any other; an error is reported although the frame is to be
  //   skipped. Without memory there are the same frames, with their addresses
  //   only.
  // Why it matters: the functions promise to call at least one of the
  //   callbacks; a caller that waits for one must not wait for ever.
#if STACKTRAIL_SUPPORTED
  static const int skips[] = {-1, 0, 1000, INT_MAX - 1, INT_MAX};

  for (int flags = 0; flags <= TEST_FLAGS_MAX; ++flags) {
    struct stacktrail_state *const flags_state =
        stacktrail_create_state(argv[0], flags, error_callback_create, NULL);

    for (size_t i = 0; i < sizeof skips / sizeof skips[0]; ++i) {
      check_skip(flags_state, flags, skips[i]);
    }
    check_simple_skip(flags_state, flags);
    check_print(flags_state);
    check_errors(flags);
#  ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC
    check_no_memory(argv[0], flags);
#  endif
  }
#else
  (void)argv;
  (void)check_skip;
  (void)check_simple_skip;
  (void)check_print;
  (void)check_errors;
#endif
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
