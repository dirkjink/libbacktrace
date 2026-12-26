// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Test for libstacktrail library.

// This program tests the externally visible interfaces of the
// libstacktrail library.

#include <libstacktrail/stacktrail.h>

#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/testing/testlib.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

// Test the backtrace function with non-inlined functions.

static int test_full(void)
    __attribute__((noinline, unused)) ATTRIBUTE_NOCLONE ATTRIBUTE_OPTNONE;
static int full_middle(int outer_line)
    __attribute__((noinline)) ATTRIBUTE_NOCLONE;
static int full_inner(int outer_line, int middle_line)
    __attribute__((noinline)) ATTRIBUTE_NOCLONE;

static int test_full(void) {
  // Returning a value here and elsewhere avoids a tailcall which
  // would mess up the backtrace.
  return full_middle(__LINE__) + 1;
}

static int full_middle(int outer_line) {
  return full_inner(outer_line, __LINE__) + 2;
}

static int full_inner(int outer_line, int middle_line) {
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
    fprintf(stderr, "test_full: unexpected return value %d\n", i);
    data.failed = 1;
  }

  if (data.index < 3) {
    fprintf(stderr,
            "test_full: not enough frames; got %zu, expected at least 3\n",
            data.index);
    data.failed = 1;
  }

  check("test_full", 0, all, inner_line, "full_inner", "stacktrail.test.c",
        &data.failed);
  check("test_full", 1, all, middle_line, "full_middle", "stacktrail.test.c",
        &data.failed);
  check("test_full", 2, all, outer_line, "test_full", "stacktrail.test.c",
        &data.failed);

  check_that("stacktrail_full noinline", !data.failed);

  return failures;
}

// Test the backtrace function with inlined functions.

static inline int test_full_inline(void) __attribute__((always_inline, unused));
static inline int full_inline_middle(int outer_line)
    __attribute__((always_inline));
static inline int full_inline_inner(int outer_line, int middle_line)
    __attribute__((always_inline));

static inline int test_full_inline(void) {
  return full_inline_middle(__LINE__) + 1;
}

static inline int full_inline_middle(int outer_line) {
  return full_inline_inner(outer_line, __LINE__) + 2;
}

static inline int full_inline_inner(int outer_line, int middle_line) {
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
    fprintf(stderr, "test_full_inline: unexpected return value %d\n", i);
    data.failed = 1;
  }

  check("test_full_inline", 0, all, inner_line, "full_inline_inner",
        "stacktrail.test.c", &data.failed);
  check("test_full_inline", 1, all, middle_line, "full_inline_middle",
        "stacktrail.test.c", &data.failed);
  check("test_full_inline", 2, all, outer_line, "test_full_inline",
        "stacktrail.test.c", &data.failed);

  check_that("stacktrail_full inline", !data.failed);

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

static int simple_inner(int outer_line, int middle_line) {
  uintptr_t addrs[20] = {0};
  struct sdata data;
  int inner_line;
  int i;

  data.addrs = &addrs[0];
  data.index = 0;
  data.max = 20;
  data.failed = 0;

  inner_line = __LINE__ + 1;
  i = stacktrail_simple(state, 0, callback_two, error_callback_two, &data);

  if (i != 0) {
    fprintf(stderr, "test_simple: unexpected return value %d\n", i);
    data.failed = 1;
  }

  if (!data.failed) {
    struct info all[20] = {0};
    struct bdata bdata;
    int j;

    bdata.all = &all[0];
    bdata.index = 0;
    bdata.max = 20;
    bdata.failed = 0;

    for (j = 0; j < 3; ++j) {
      i = stacktrail_pcinfo(state, addrs[j], callback_one, error_callback_one,
                            &bdata);
      if (i != 0) {
        fprintf(stderr,
                ("test_simple: unexpected return value "
                 "from stacktrail_pcinfo %d\n"),
                i);
        bdata.failed = 1;
      }
      if (!bdata.failed && bdata.index != (size_t)j + 1) {
        fprintf(stderr,
                ("wrong number of calls from stacktrail_pcinfo "
                 "got %u expected %d\n"),
                (unsigned int)bdata.index, j + 1);
        bdata.failed = 1;
      }
    }

    check("test_simple", 0, all, inner_line, "simple_inner",
          "stacktrail.test.c", &bdata.failed);
    check("test_simple", 1, all, middle_line, "simple_middle",
          "stacktrail.test.c", &bdata.failed);
    check("test_simple", 2, all, outer_line, "test_simple", "stacktrail.test.c",
          &bdata.failed);

    if (bdata.failed) {
      data.failed = 1;
    }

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

// Test the stacktrail_simple function with inlined functions.

static inline int test_simple_inline(void)
    __attribute__((always_inline, unused));
static inline int simple_inline_middle(int outer_line)
    __attribute__((always_inline));
static inline int simple_inline_inner(int outer_line, int middle_line)
    __attribute__((always_inline));

static inline int test_simple_inline(void) {
  return simple_inline_middle(__LINE__) + 1;
}

static inline int simple_inline_middle(int outer_line) {
  return simple_inline_inner(outer_line, __LINE__) + 2;
}

static inline int simple_inline_inner(int outer_line, int middle_line) {
  uintptr_t addrs[20] = {0};
  struct sdata data;
  int inner_line;
  int i;

  data.addrs = &addrs[0];
  data.index = 0;
  data.max = 20;
  data.failed = 0;

  inner_line = __LINE__ + 1;
  i = stacktrail_simple(state, 0, callback_two, error_callback_two, &data);

  if (i != 0) {
    fprintf(stderr, "test_simple_inline: unexpected return value %d\n", i);
    data.failed = 1;
  }

  if (!data.failed) {
    struct info all[20] = {0};
    struct bdata bdata;

    bdata.all = &all[0];
    bdata.index = 0;
    bdata.max = 20;
    bdata.failed = 0;

    i = stacktrail_pcinfo(state, addrs[0], callback_one, error_callback_one,
                          &bdata);
    if (i != 0) {
      fprintf(stderr,
              ("test_simple_inline: unexpected return value "
               "from stacktrail_pcinfo %d\n"),
              i);
      bdata.failed = 1;
    }

    check("test_simple_inline", 0, all, inner_line, "simple_inline_inner",
          "stacktrail.test.c", &bdata.failed);
    check("test_simple_inline", 1, all, middle_line, "simple_inline_middle",
          "stacktrail.test.c", &bdata.failed);
    check("test_simple_inline", 2, all, outer_line, "test_simple_inline",
          "stacktrail.test.c", &bdata.failed);

    if (bdata.failed) {
      data.failed = 1;
    }
  }

  check_that("stacktrail_simple inline", !data.failed);

  return failures;
}

// A variable to look up.

int global = 1;

#define MIN_DESCRIPTOR 3
#define MAX_DESCRIPTOR 10

static int fstat_status[MAX_DESCRIPTOR];

// Check files that are available.

static void check_available_files(void) {
  struct stat s;
  for (unsigned i = MIN_DESCRIPTOR; i < MAX_DESCRIPTOR; i++) {
    fstat_status[i] = fstat((int)i, &s);
  }
}

// Test that stacktrail_full counts inlined functions when skipping
// frames.

static inline int test_skip_inline(int skip, int moredata)
    __attribute__((always_inline, unused));
static inline int skip_inline_middle(int skip, int moredata, int outer_line)
    __attribute__((always_inline));
static inline int skip_inline_inner(int skip, int moredata, int outer_line,
                                    int middle_line)
    __attribute__((always_inline));

// A state that passes additional data to the callback.

static void *moredata_state;

// Callback used with that state.

static int callback_moredata(void *vdata, uintptr_t pc, const char *filename,
                             int lineno, const char *function) {
  struct stacktrail_moredata *md = (struct stacktrail_moredata *)vdata;

  return callback_one(md->stacktrail_data, pc, filename, lineno, function);
}

static inline int test_skip_inline(int skip, int moredata) {
  return skip_inline_middle(skip, moredata, __LINE__) + 1;
}

static inline int skip_inline_middle(int skip, int moredata, int outer_line) {
  return skip_inline_inner(skip, moredata, outer_line, __LINE__) + 2;
}

static inline int skip_inline_inner(int skip, int moredata, int outer_line,
                                    int middle_line) {
  struct info all[20] = {0};
  struct bdata data;
  char test[64];
  int i;

  data.all = &all[0];
  data.index = 0;
  data.max = 20;
  data.failed = 0;

  i = stacktrail_full(moredata ? moredata_state : state, skip,
                      moredata ? callback_moredata : callback_one,
                      error_callback_one, &data);

  if (i != 0) {
    fprintf(stderr, "test_skip_inline: unexpected return value %d\n", i);
    data.failed = 1;
  }

  if (skip == 1) {
    check("test_skip_inline", 0, all, middle_line, "skip_inline_middle",
          "stacktrail.test.c", &data.failed);
  }
  check("test_skip_inline", 2 - skip, all, outer_line, "test_skip_inline",
        "stacktrail.test.c", &data.failed);

  (void)snprintf(test, sizeof test, "stacktrail_full inline skip %d%s", skip,
                 moredata ? " moredata" : "");
  check_that(test, !data.failed);

  return failures;
}

// Check that are no files left open.

static void check_open_files(void) {
  for (unsigned i = MIN_DESCRIPTOR; i < MAX_DESCRIPTOR; i++) {
    if (fstat_status[i] != 0 && close((int)i) == 0) {
      fprintf(stderr, "ERROR: descriptor %d still open after tests complete\n",
              i);
      ++failures;
    }
  }
}

// Run all the tests.

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: every function of the public API on this program
  //   itself: stacktrail_full(), stacktrail_simple(), stacktrail_pcinfo()
  //   and stacktrail_syminfo(), with and without inlined functions, and
  //   the number of frames to skip.
  // Success criteria: each frame has the file, the line and the
  //   function of the call in this source, and no file stays open.
  // Why it matters: this is what the library is for. The same program
  //   runs with compressed, separate and other versions of debug
  //   information, so a format that is read wrongly shows up here.
  check_available_files();

  state = stacktrail_create_state(argv[0], STACKTRAIL_SUPPORTS_THREADS,
                                  error_callback_create, NULL);

#if STACKTRAIL_SUPPORTED
  test_full();
  test_full_inline();
  test_simple();
  test_simple_inline();
  moredata_state = stacktrail_create_state(
      argv[0], STACKTRAIL_SUPPORTS_THREADS | STACKTRAIL_FLAG_MOREDATA,
      error_callback_create, NULL);
  test_skip_inline(1, 0);
  test_skip_inline(2, 0);
  test_skip_inline(1, 1);
  test_skip_inline(2, 1);
#  if STACKTRAIL_SUPPORTS_DATA
  check_variable("global", &global, sizeof global, callback_three);
#  endif
#endif

  check_open_files();

  exit(failures ? EXIT_FAILURE : EXIT_SUCCESS);
}
