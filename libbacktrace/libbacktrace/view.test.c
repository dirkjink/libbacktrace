// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libbacktrace/backtrace.h>
#include <libbacktrace/private/config.h>
#include <libbacktrace/private/internal.h>
#include <libbacktrace/private/platform_config.h>
#include <libbacktrace/testing/object_file.h>
#include <libbacktrace/testing/testlib.h>

#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { FILE_SIZE = 100 };

#if !LIBBACKTRACE_IS(DOS_PATHS)

static void check_no_view(const char *test, struct backtrace_state *file_state,
                          int descriptor, const char *error) {
  struct lookup result;
  struct backtrace_view view;

  memset(&result, 0, sizeof result);
  check_that(test, backtrace_get_view(file_state, descriptor, 0, FILE_SIZE,
                                      lookup_on_error, &result, &view) == 0);
  check_error(test, &result, error);
}

#endif  // !LIBBACKTRACE_IS(DOS_PATHS)

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: views of a file, with mmap() and, in the variant "alloc",
  //   with read(): the file, a descriptor that is not open, and one that may
  //   only be written; and closing a descriptor that is not open.
  // Success criteria: the view has the bytes of the file; everything else
  //   returns 0 and reports one error.
  // Why it matters: the readers go on with a view only if there is one; a
  //   failure without a result of 0 would make them read any memory.
  struct object_file file = {.size = 0};
  struct lookup result;
  struct backtrace_state *file_state;
  struct backtrace_view view;
  char path[1024];
  int descriptor;

  memset(&result, 0, sizeof result);
  for (uint64_t i = 0; i < FILE_SIZE; ++i) {
    object_file_put(&file, i, 1);
  }
  object_file_path(path, sizeof path, argv[0]);
  object_file_write(&file, path);
  file_state = backtrace_create_state(NULL, 0, lookup_on_error, &result);
  descriptor = backtrace_open(path, lookup_on_error, &result, NULL);
  if (file_state == NULL || descriptor < 0 ||
      !backtrace_get_view(file_state, descriptor, 0, FILE_SIZE, lookup_on_error,
                          &result, &view)) {
    check_that("view of a file", 0);
    return EXIT_FAILURE;
  }
  check_that("view of a file", memcmp(view.data, file.data, FILE_SIZE) == 0);
  backtrace_release_view(file_state, &view, lookup_on_error, &result);
  check_that("close the file",
             backtrace_close(descriptor, lookup_on_error, &result) == 1 &&
                 result.errors == 0);

  // The C library of Windows ends the program for a descriptor that is not
  // open.
#if !LIBBACKTRACE_IS(DOS_PATHS)
  check_no_view("descriptor that is not open", file_state, descriptor, "");
  check_that("close it again",
             backtrace_close(descriptor, lookup_on_error, &result) == 0);
  check_error("close it again", &result, "close");
  descriptor = open(path, O_WRONLY);
  check_that("open for writing", descriptor >= 0);
  check_no_view("file that cannot be read", file_state, descriptor, "");
  (void)close(descriptor);
#endif

  object_file_remove(path);
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
