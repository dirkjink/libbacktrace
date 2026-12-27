// SPDX-FileCopyrightText: 2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor
//
// SPDX-License-Identifier: BSD-3-Clause

// Test for libstacktrail library with moredata flag.

// This program tests the externally visible interfaces of the
// libstacktrail library.

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/testing/testlib.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

// stacktrail_syminfo_callback with moredata flag.

static void md_callback_three(void *vdata, uintptr_t pc, const char *symname,
                              uintptr_t symval, uintptr_t symsize)
    __attribute__((unused));

static void md_callback_three(void *vdata, uintptr_t pc, const char *symname,
                              uintptr_t symval, uintptr_t symsize) {
  struct stacktrail_moredata *md = (struct stacktrail_moredata *)vdata;
  struct symdata *data = (struct symdata *)md->stacktrail_data;

  if (md->stacktrail_version != STACKTRAIL_MOREDATA_VERSION) {
    fprintf(stderr,
            "md_callback_three: wrong moredata version: got %u, want %u\n",
            md->stacktrail_version, STACKTRAIL_MOREDATA_VERSION);
    data->failed = 1;
    return;
  }

  if (md->stacktrail_decl_lineno != 0) {
    fprintf(stderr, "md_callback_three: unexpected non-zero decl_lineno %d\n",
            md->stacktrail_decl_lineno);
    data->failed = 1;
    return;
  }

  callback_three((void *)data, pc, symname, symval, symsize);
}

// Test the backtrace function with non-inlined functions.

static int test_full(void)
    __attribute__((noinline, unused)) ATTRIBUTE_NOCLONE ATTRIBUTE_OPTNONE;
static int full_middle(int outer_line)
    __attribute__((noinline)) ATTRIBUTE_NOCLONE;
static int full_inner(int outer_line, int middle_line)
    __attribute__((noinline)) ATTRIBUTE_NOCLONE;

static int test_full(void) { return full_middle(__LINE__) + 1; }

static int full_middle(int outer_line) {
  return full_inner(outer_line, __LINE__) + 2;
}

static int full_inner(int outer_line, int middle_line) {
  struct info all[20] = {0};
  struct mdinfo mdall[20] = {0};
  struct mddata data;
  int inner_line;
  int i;

  data.bdata.all = &all[0];
  data.bdata.index = 0;
  data.bdata.max = 20;
  data.bdata.failed = 0;
  data.mdall = &mdall[0];

  inner_line = __LINE__ + 1;
  i = stacktrail_full(state, 0, md_callback_one, error_callback_one, &data);

  if (i != 0) {
    fprintf(stderr, "test_full: unexpected return value %d\n", i);
    data.bdata.failed = 1;
  }

  if (data.bdata.index < 3) {
    fprintf(stderr,
            "test_full: not enough frames; got %zu, expected at least 3\n",
            data.bdata.index);
    data.bdata.failed = 1;
  }

  check("test_full", 0, all, inner_line, "full_inner", "moredata.test.c",
        &data.bdata.failed);
  check("test_full", 1, all, middle_line, "full_middle", "moredata.test.c",
        &data.bdata.failed);
  check("test_full", 2, all, outer_line, "test_full", "moredata.test.c",
        &data.bdata.failed);

  if (!data.bdata.failed) {
    // The definition of test_full is one line, and full_middle begins one line
    // before its call.
    if (data.mdall[1].decl_lineno != middle_line - 1) {
      fprintf(
          stderr,
          "test_full: incorrect full_middle decl_lineno; got %d, expected %d\n",
          data.mdall[1].decl_lineno, middle_line - 1);
      data.bdata.failed = 1;
    }
    if (data.mdall[2].decl_lineno != outer_line) {
      fprintf(
          stderr,
          "test_full: incorrect test_full decl_lineno; got %d, expected %d\n",
          data.mdall[2].decl_lineno, outer_line);
      data.bdata.failed = 1;
    }
  }

  check_that("stacktrail_full noinline", !data.bdata.failed);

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
  const int inner_decl = __LINE__ - 1;
  struct info all[20] = {0};
  struct mdinfo mdall[20] = {0};
  struct mddata data;
  int inner_line;
  int i;

  data.bdata.all = &all[0];
  data.bdata.index = 0;
  data.bdata.max = 20;
  data.bdata.failed = 0;
  data.mdall = &mdall[0];

  inner_line = __LINE__ + 1;
  i = stacktrail_full(state, 0, md_callback_one, error_callback_one, &data);

  if (i != 0) {
    fprintf(stderr, "test_full_inline: unexpected return value %d\n", i);
    data.bdata.failed = 1;
  }

  check("test_full_inline", 0, all, inner_line, "full_inline_inner",
        "moredata.test.c", &data.bdata.failed);
  check("test_full_inline", 1, all, middle_line, "full_inline_middle",
        "moredata.test.c", &data.bdata.failed);
  check("test_full_inline", 2, all, outer_line, "test_full_inline",
        "moredata.test.c", &data.bdata.failed);

  if (!data.bdata.failed) {
    // The other two definitions begin one line before the call.
    const int want[] = {inner_decl, middle_line - 1, outer_line - 1};

    for (int j = 0; j < 3; ++j) {
      if (mdall[j].decl_lineno != want[j]) {
        fprintf(stderr,
                "test_full_inline: [%d]: incorrect decl_lineno; got %d, "
                "expected %d\n",
                j, mdall[j].decl_lineno, want[j]);
        data.bdata.failed = 1;
      }
    }
  }

  check_that("stacktrail_full inline", !data.bdata.failed);

  return failures;
}

// A variable to look up.

int global = 1;

// Run all the tests.

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: the flag MOREDATA of stacktrail_create_state(): the
  //   callbacks get a struct stacktrail_moredata.
  // Success criteria: the struct has the version expected and the line
  //   of the declaration of each function, also of inlined ones.
  // Why it matters: the flag changes what the first argument of a
  //   callback points to; a callback that relies on it would read other
  //   data.
  state = stacktrail_create_state(
      argv[0], STACKTRAIL_SUPPORTS_THREADS | STACKTRAIL_FLAG_MOREDATA,
      error_callback_create, NULL);

#if STACKTRAIL_SUPPORTED
  test_full();
  test_full_inline();
#  if STACKTRAIL_SUPPORTS_DATA
  check_variable("global", &global, sizeof global, md_callback_three);
#  endif
#endif

  exit(failures ? EXIT_FAILURE : EXIT_SUCCESS);
}
