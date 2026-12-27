// SPDX-FileCopyrightText: 2020-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Minidebug test for libstacktrail library.

// This program tests using libstacktrail with a program that uses the
// minidebuginfo format in a .gnu_debugdata section.  See
// https://sourceware.org/gdb/current/onlinedocs/gdb/MiniDebugInfo.html
// for a bit more information about minidebuginfo.  What is relevant
// for libstacktrail is that we have just a symbol table, with no debug
// info, so we should be able to do a function backtrace, but we can't
// do a file/line backtrace.

#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/testing/testlib.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int test_full(void)
    __attribute__((noinline, unused)) ATTRIBUTE_NOCLONE ATTRIBUTE_OPTNONE;
static int full_middle(int outer_line)
    __attribute__((noinline)) ATTRIBUTE_NOCLONE;
static int full_inner(int outer_line, int middle_line)
    __attribute__((noinline)) ATTRIBUTE_NOCLONE;

// Collected PC values.

static uintptr_t addrs[20] = {0};

// The backtrace callback function.  This is like callback_one in
// testlib.c, but it saves the PC also.

static int callback_mtest(void *vdata, uintptr_t pc, const char *filename,
                          int lineno, const char *function) {
  struct bdata *data = (struct bdata *)vdata;

  if (data->index >= sizeof addrs / sizeof addrs[0]) {
    fprintf(stderr, "callback_mtest: callback called too many times\n");
    data->failed = 1;
    return 1;
  }

  addrs[data->index] = pc;

  return callback_one(vdata, pc, filename, lineno, function);
}

// Test the backtrace function with non-inlined functions.  (We don't
// test with inlined functions because they won't work with minidebug
// anyhow.)

static int test_full(void) {
  // Returning a value here and elsewhere avoids a tailcall which
  // would mess up the backtrace.
  return full_middle(__LINE__) + 1;
}

static int full_middle(int outer_line) {
  return full_inner(outer_line, __LINE__) + 2;
}

static int full_inner(int outer_line __attribute__((unused)),
                      int middle_line __attribute__((unused))) {
  struct info all[20] = {0};
  struct bdata data;
  int i;
  size_t j;

  data.all = &all[0];
  data.index = 0;
  data.max = 20;
  data.failed = 0;

  i = stacktrail_full(state, 0, callback_mtest, error_callback_one, &data);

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

  // When using minidebug we don't expect the function name here.

  for (j = 0; j < 3 && j < data.index; j++) {
    if (all[j].function == NULL) {
      struct symdata symdata;

      symdata.name = NULL;
      symdata.val = 0;
      symdata.size = 0;
      symdata.failed = 0;

      i = stacktrail_syminfo(state, addrs[j], callback_three,
                             error_callback_three, &symdata);
      if (i == 0) {
        fprintf(stderr,
                ("test_full: [%zu], unexpected return value from "
                 "stacktrail_syminfo %d\n"),
                j, i);
        data.failed = 1;
      } else if (symdata.name == NULL) {
        fprintf(stderr, "test_full: [%zu]: syminfo did not find name\n", j);
        data.failed = 1;
      } else {
        all[j].function = strdup(symdata.name);
      }
    }
  }

  if (data.index > 0) {
    if (all[0].function == NULL) {
      fprintf(stderr, "test_full: [0]: missing function name\n");
      data.failed = 1;
    } else if (strcmp(all[0].function, "full_inner") != 0) {
      fprintf(stderr, "test_full: [0]: got %s expected %s\n", all[0].function,
              "full_inner");
      data.failed = 1;
    }
  }

  if (data.index > 1) {
    if (all[1].function == NULL) {
      fprintf(stderr, "test_full: [1]: missing function name\n");
      data.failed = 1;
    } else if (strcmp(all[1].function, "full_middle") != 0) {
      fprintf(stderr, "test_full: [1]: got %s expected %s\n", all[1].function,
              "full_middle");
      data.failed = 1;
    }
  }

  if (data.index > 2) {
    if (all[2].function == NULL) {
      fprintf(stderr, "test_full: [2]: missing function name\n");
      data.failed = 1;
    } else if (strcmp(all[2].function, "test_full") != 0) {
      fprintf(stderr, "test_full: [2]: got %s expected %s\n", all[2].function,
              "test_full");
      data.failed = 1;
    }
  }

  check_that("stacktrail_full noinline", !data.failed);

  return failures;
}

// Test the stacktrail_simple function with non-inlined functions.

static int test_simple(void)
    __attribute__((noinline, unused)) ATTRIBUTE_NOCLONE ATTRIBUTE_OPTNONE;
static int simple_middle(int outer_line)
    __attribute__((noinline)) ATTRIBUTE_NOCLONE;
static int simple_inner(int outer_line, int middle_line)
    __attribute__((noinline)) ATTRIBUTE_NOCLONE;

static int test_simple(void) { return simple_middle(__LINE__) + 1; }

static int simple_middle(int outer_line) {
  return simple_inner(outer_line, __LINE__) + 2;
}

static int simple_inner(int outer_line __attribute__((unused)),
                        int middle_line __attribute__((unused))) {
  uintptr_t addrs[20] = {0};
  struct sdata data;
  int i;

  data.addrs = &addrs[0];
  data.index = 0;
  data.max = 20;
  data.failed = 0;

  i = stacktrail_simple(state, 0, callback_two, error_callback_two, &data);

  if (i != 0) {
    fprintf(stderr, "test_simple: unexpected return value %d\n", i);
    data.failed = 1;
  }

  if (!data.failed) {
    int j;

    for (j = 0; j < 3; ++j) {
      struct symdata symdata;

      symdata.name = NULL;
      symdata.val = 0;
      symdata.size = 0;
      symdata.failed = 0;

      i = stacktrail_syminfo(state, addrs[j], callback_three,
                             error_callback_three, &symdata);
      if (i == 0) {
        fprintf(stderr,
                ("test_simple: [%d]: unexpected return value "
                 "from stacktrail_syminfo %d\n"),
                j, i);
        symdata.failed = 1;
      }

      if (!symdata.failed) {
        const char *expected;

        switch (j) {
          case 0:
            expected = "simple_inner";
            break;
          case 1:
            expected = "simple_middle";
            break;
          case 2:
            expected = "test_simple";
            break;
          default:
            abort();
        }

        if (symdata.name == NULL) {
          fprintf(stderr, "test_simple: [%d]: NULL syminfo name\n", j);
          symdata.failed = 1;
        }
        // Use strncmp, not strcmp, because GCC might create a
        // clone.
        else if (strncmp(symdata.name, expected, strlen(expected)) != 0) {
          fprintf(stderr,
                  ("test_simple: [%d]: unexpected syminfo name "
                   "got %s expected %s\n"),
                  j, symdata.name, expected);
          symdata.failed = 1;
        }
      }

      if (symdata.failed) {
        data.failed = 1;
      }
    }
  }

  check_that("stacktrail_simple noinline", !data.failed);

  return failures;
}

// A variable to look up.

int global = 1;

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: backtraces of this program from its symbol table:
  //   full, simple and stacktrail_syminfo() for a variable.
  // Success criteria: each frame has the function of the call in this
  //   source.
  // Why it matters: the copies of this program have only the compressed
  //   symbol table of a "mini debug info", which this shows is found
  //   and read.
  state = stacktrail_create_state(argv[0], STACKTRAIL_SUPPORTS_THREADS,
                                  error_callback_create, NULL);

#if STACKTRAIL_SUPPORTED
  test_full();
  test_simple();
#  if STACKTRAIL_SUPPORTS_DATA
  check_variable("global", &global, sizeof global, callback_three);
#  endif
#endif

  exit(failures ? EXIT_FAILURE : EXIT_SUCCESS);
}
