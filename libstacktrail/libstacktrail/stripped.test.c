// SPDX-FileCopyrightText: 2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor
//
// SPDX-License-Identifier: BSD-3-Clause

// Test for libstacktrail library with no debug info.

// Test libstacktrail when there is no debug info.

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/testing/testlib.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The check function for a stripped executable.

static void stripped_check(const char *name, int index, const struct info *all,
                           const char *want_function, int *failed) {
  if (*failed) {
    return;
  }
  if (all[index].filename != NULL) {
    fprintf(stderr, "%s: [%d]: unexpected file name in stripped program\n",
            name, index);
    *failed = 1;
  }
  if (all[index].function == NULL) {
    fprintf(stderr, "%s: [%d]: missing function name\n", name, index);
    *failed = 1;
    return;
  }
  if (all[index].lineno != 0) {
    fprintf(stderr, "%s: [%d]: got %d expected 0\n", name, index,
            all[index].lineno);
    *failed = 1;
  }
  if (strcmp(all[index].function, want_function) != 0) {
    fprintf(stderr, "%s: [%d]: got %s expected %s\n", name, index,
            all[index].function, want_function);
    *failed = 1;
  }
}

static int test_full(int mdtest)
    __attribute__((noinline, unused)) ATTRIBUTE_NOCLONE ATTRIBUTE_OPTNONE;
static int full_middle(int mdtest, int outer_line)
    __attribute__((noinline)) ATTRIBUTE_NOCLONE;
static int full_inner(int mdtest, int outer_line, int middle_line)
    __attribute__((noinline)) ATTRIBUTE_NOCLONE;

static int test_full(int mdtest) { return full_middle(mdtest, __LINE__) + 1; }

static int full_middle(int mdtest, int outer_line) {
  return full_inner(mdtest, outer_line, __LINE__) + 2;
}

static int full_inner(int mdtest, int outer_line ATTRIBUTE_UNUSED,
                      int middle_line ATTRIBUTE_UNUSED) {
  struct info all[20] = {0};
  struct mdinfo mdall[20] = {0};
  struct bdata bdata;
  struct mddata mddata;
  void *data;
  stacktrail_full_callback callback;
  int i;
  int failed;
  size_t index;

  bdata.all = &all[0];
  bdata.index = 0;
  bdata.max = 20;
  bdata.failed = 0;
  data = (void *)&bdata;
  callback = callback_one;

  if (mdtest) {
    mddata.bdata = bdata;
    mddata.mdall = &mdall[0];
    data = (void *)&mddata;
    callback = md_callback_one;
  }

  i = stacktrail_full(state, 0, callback, error_callback_one, data);

  failed = mdtest ? mddata.bdata.failed : bdata.failed;

  if (i != 0) {
    fprintf(stderr, "test_full: unexpected return value %d\n", i);
    failed = 1;
  }

  index = mdtest ? mddata.bdata.index : bdata.index;
  if (index < 3) {
    fprintf(stderr,
            "test_full: not enough frames; got %zu, expected at least 3\n",
            index);
    failed = 1;
  }

  stripped_check("test_full", 0, all, "full_inner", &failed);
  stripped_check("test_full", 1, all, "full_middle", &failed);
  stripped_check("test_full", 2, all, "test_full", &failed);

  check_that(
      mdtest ? "stacktrail_full noinline mdtest" : "stacktrail_full noinline",
      !failed);

  return failures;
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: stacktrail_full() on a program without debug
  //   information, with and without the flag MOREDATA.
  // Success criteria: the frames have the names of the functions from
  //   the symbol table, and neither file nor line.
  // Why it matters: released programs are often stripped of debug
  //   information; the names alone are still useful.
  state = stacktrail_create_state(argv[0], STACKTRAIL_SUPPORTS_THREADS,
                                  error_callback_create, NULL);

#if STACKTRAIL_SUPPORTED
  test_full(0);
#endif

  state = stacktrail_create_state(
      argv[0], STACKTRAIL_SUPPORTS_THREADS | STACKTRAIL_FLAG_MOREDATA,
      error_callback_create, NULL);

#if STACKTRAIL_SUPPORTED
  test_full(1);
#endif

  exit(failures ? EXIT_FAILURE : EXIT_SUCCESS);
}
