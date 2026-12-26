// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/private/platform_config.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { FILE_SIZE = 100 };

#if !LIBSTACKTRAIL_IS(DOS_PATHS)

static void check_no_view(const char *test, struct stacktrail_state *file_state,
                          int descriptor, const char *error) {
  struct lookup result;
  struct stacktrail_view view;

  memset(&result, 0, sizeof result);
  check_that(test, stacktrail_get_view(file_state, descriptor, 0, FILE_SIZE,
                                       lookup_on_error, &result, &view) == 0);
  check_error(test, &result, error);
}

#endif  // !LIBSTACKTRAIL_IS(DOS_PATHS)

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: views of a file, with mmap() and, in the variant "alloc",
  //   with read(): the file, nothing of it, a descriptor that is not open, and
  //   one that may only be written, on 32-bit systems a view of 4 GiB; and
  //   closing a descriptor that is not open.
  // Success criteria: the view has the bytes of the file; an empty one is no
  //   error, because a file may have an empty table; everything else
  //   returns 0 and reports one error.
  // Why it matters: the readers go on with a view only if there is one; a
  //   failure without a result of 0 would make them read any memory.
  struct object_file file = {.size = 0};
  struct lookup result;
  struct stacktrail_state *file_state;
  struct stacktrail_view view;
  char path[1024];
  int descriptor;

  memset(&result, 0, sizeof result);
  for (uint64_t i = 0; i < FILE_SIZE; ++i) {
    object_file_put(&file, i, 1);
  }
  object_file_path(path, sizeof path, argv[0]);
  object_file_write(&file, path);
  file_state = stacktrail_create_state(NULL, 0, lookup_on_error, &result);
  descriptor = stacktrail_open(path, lookup_on_error, &result, NULL);
  if (file_state == NULL || descriptor < 0 ||
      !stacktrail_get_view(file_state, descriptor, 0, FILE_SIZE,
                           lookup_on_error, &result, &view)) {
    check_that("view of a file", 0);
    return EXIT_FAILURE;
  }
  check_that("view of a file", memcmp(view.data, file.data, FILE_SIZE) == 0);
  stacktrail_release_view(file_state, &view, lookup_on_error, &result);
  // At the start of a page and inside of it.
  for (off_t offset = 0; offset <= 1; ++offset) {
    check_that("empty view",
               stacktrail_get_view(file_state, descriptor, offset, 0,
                                   lookup_on_error, &result, &view) &&
                   view.data != NULL && view.len == 0);
    stacktrail_release_view(file_state, &view, lookup_on_error, &result);
    check_that("empty view without an error", result.errors == 0);
  }
  check_that("close the file",
             stacktrail_close(descriptor, lookup_on_error, &result) == 1 &&
                 result.errors == 0);

#if SIZE_MAX == UINT32_MAX && !LIBSTACKTRAIL_IS(DOS_PATHS)
  // A part of 4 GiB - 1 in a larger file fits size_t, but its pages do not.
  if (sizeof(off_t) == sizeof(uint64_t)) {
    struct lookup large;

    descriptor = open(path, O_RDWR);
    check_that("make the file larger",
               descriptor >= 0 &&
                   ftruncate(descriptor, (off_t)(UINT64_C(5) << 30)) == 0);
    memset(&large, 0, sizeof large);
    check_that("view of all addresses",
               stacktrail_get_view(file_state, descriptor, 0x40, UINT32_MAX,
                                   lookup_on_error, &large, &view) == 0);
    check_error("view of all addresses", &large, "");
    (void)close(descriptor);
  }
#endif

  // The C library of Windows ends the program for a descriptor that is not
  // open.
#if !LIBSTACKTRAIL_IS(DOS_PATHS)
  check_no_view("descriptor that is not open", file_state, descriptor, "");
  check_that("close it again",
             stacktrail_close(descriptor, lookup_on_error, &result) == 0);
  check_error("close it again", &result, "close");
  descriptor = open(path, O_WRONLY);
  check_that("open for writing", descriptor >= 0);
  check_no_view("file that cannot be read", file_state, descriptor, "");
  (void)close(descriptor);
#endif

  object_file_remove(path);
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
