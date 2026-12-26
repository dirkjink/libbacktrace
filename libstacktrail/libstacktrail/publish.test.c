// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <stdint.h>
#include <stdlib.h>

// Functions of which only the addresses count.

static int report_name(
    struct stacktrail_state *state ATTRIBUTE_UNUSED, uintptr_t address,
    stacktrail_syminfo_callback callback,
    stacktrail_error_callback error_callback ATTRIBUTE_UNUSED, void *data) {
  callback(data, address, "name", address, 1);
  return 1;
}

static int report_no_name(
    struct stacktrail_state *state ATTRIBUTE_UNUSED, uintptr_t address,
    stacktrail_syminfo_callback callback,
    stacktrail_error_callback error_callback ATTRIBUTE_UNUSED, void *data) {
  callback(data, address, NULL, 0, 0);
  return 1;
}

static int own_line(struct stacktrail_state *state ATTRIBUTE_UNUSED,
                    uintptr_t pc, stacktrail_full_callback callback,
                    stacktrail_error_callback error_callback ATTRIBUTE_UNUSED,
                    void *data) {
  return callback(data, pc, "own", 1, NULL);
}

static int line_of_other_thread(
    struct stacktrail_state *state ATTRIBUTE_UNUSED, uintptr_t pc,
    stacktrail_full_callback callback,
    stacktrail_error_callback error_callback ATTRIBUTE_UNUSED, void *data) {
  return callback(data, pc, "other", 2, NULL);
}

static int no_line(struct stacktrail_state *state ATTRIBUTE_UNUSED,
                   uintptr_t pc, stacktrail_full_callback callback,
                   stacktrail_error_callback error_callback ATTRIBUTE_UNUSED,
                   void *data) {
  return callback(data, pc, NULL, 0, NULL);
}

static void check_symbols(int flags) {
  static const struct {
    const char *test;
    syminfo present;
    int found_sym;
    syminfo expected;
  } cases[] = {
      {"symbols, first thread", NULL, 1, report_name},
      {"no symbols, first thread", NULL, 0, report_no_name},
      {"symbols after a thread without", report_no_name, 1, report_name},
      {"no symbols after a thread without", report_no_name, 0, report_no_name},
      {"symbols after a thread with them", report_name, 1, report_name},
      {"no symbols after a thread with them", report_name, 0, report_name}};

  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
    struct stacktrail_state *state =
        stacktrail_create_state(NULL, flags, NULL, NULL);

    if (state == NULL) {
      check_that("create a state", 0);
      return;
    }
    state->syminfo_fn = cases[i].present;
    (void)stacktrail_publish(state, cases[i].found_sym, report_name,
                             report_no_name, own_line, no_line);
    check_that(cases[i].test, state->syminfo_fn == cases[i].expected);
  }
}

static void check_lines(int flags) {
  // A thread without lines has NO_LINE as its own function.
  static const struct {
    const char *test;
    fileline present;
    fileline own;
    fileline expected;
  } cases[] = {{"lines, first thread", NULL, own_line, own_line},
               {"no lines, first thread", NULL, no_line, no_line},
               {"lines after a thread without", no_line, own_line, own_line},
               {"no lines after a thread without", no_line, no_line, no_line},
               {"lines after a thread with them", line_of_other_thread,
                own_line, line_of_other_thread},
               {"no lines after a thread with them", line_of_other_thread,
                no_line, line_of_other_thread}};

  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
    struct stacktrail_state *state =
        stacktrail_create_state(NULL, flags, NULL, NULL);

    if (state == NULL) {
      check_that("create a state", 0);
      return;
    }
    state->fileline_fn = cases[i].present;
    check_that(cases[i].test,
               stacktrail_publish(state, 0, report_name, report_no_name,
                                  cases[i].own, no_line) == cases[i].expected);
    // The caller stores the result.
    check_that("the function in the state",
               state->fileline_fn == cases[i].present);
  }
}

int main(int argc ATTRIBUTE_UNUSED, char **argv ATTRIBUTE_UNUSED) {
  // What is tested: stacktrail_publish(), which decides what remains when
  //   several threads read the files at once: every combination of nothing, a
  //   thread without symbols or lines and one with them, before this one, with
  //   and without the flag for threads.
  // Success criteria: symbols and lines replace the function that has none,
  //   and never the other way round; of two threads with lines, the first
  //   counts.
  // Why it matters: one thread can fail, for example without memory, while
  //   another one succeeds. Its result must not be lost for the rest of the
  //   program.
  for (int flags = 0; flags <= STACKTRAIL_SUPPORTS_THREADS; ++flags) {
    check_symbols(flags);
    check_lines(flags);
  }
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
