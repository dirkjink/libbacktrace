// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

enum { FILE_SIZE = 100, PART_SIZE = 7 };

// Whether every second call of partial_read() is interrupted by a signal, and
// whether every call fails.
static int interrupted;
static int broken;

// read() that delivers a file in small parts, as a network may do.
static ssize_t partial_read(int descriptor, void *buffer, size_t size) {
  static int calls;

  ++calls;
  if (broken || (interrupted && calls % 2 == 1)) {
    errno = broken ? EIO : EINTR;
    return -1;
  }
  return (ssize_t)read(descriptor, buffer, size < PART_SIZE ? size : PART_SIZE);
}

// All headers are included above, so that only the code calls the replacement.
#define read partial_read
// The same code with the function replaced.
// NOLINTNEXTLINE(bugprone-suspicious-include)
#include <libstacktrail/read.c>
#undef read

static void test_view(const char *test, int descriptor, off_t offset,
                      uint64_t size, const char *error) {
  struct lookup result;
  struct stacktrail_state *file_state;
  struct stacktrail_view view;
  int right = 1;

  memset(&result, 0, sizeof result);
  file_state = stacktrail_create_state(NULL, 0, lookup_on_error, &result);
  if (!stacktrail_get_view(file_state, descriptor, offset, size,
                           lookup_on_error, &result, &view)) {
    check_error(test, &result, error == NULL ? "no error expected" : error);
    return;
  }
  for (uint64_t i = 0; i < size; ++i) {
    right &= ((const unsigned char *)view.data)[i] == (uint64_t)offset + i;
  }
  check_that(test, right && error == NULL && result.errors == 0);
  stacktrail_release_view(file_state, &view, lookup_on_error, &result);
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: a view of a file without mmap(), with a read() that
  //   delivers 7 bytes at a time, is interrupted by signals, or fails.
  // Success criteria: the view has the bytes of the file; a view beyond the
  //   end of the file and an error of read() are reported once.
  // Why it matters: read() may always deliver less than asked for; wrong
  //   bytes would give wrong names without an error.
  struct object_file file = {.size = 0};
  struct lookup errors;
  char path[1024];
  int does_not_exist;
  int descriptor;

  memset(&errors, 0, sizeof errors);
  for (uint64_t i = 0; i < FILE_SIZE; ++i) {
    object_file_put(&file, i, 1);
  }
  object_file_path(path, sizeof path, argv[0]);
  object_file_write(&file, path);
  descriptor = stacktrail_open(path, lookup_on_error, &errors, &does_not_exist);
  check_that("open the file", descriptor >= 0);

  test_view("whole file", descriptor, 0, FILE_SIZE, NULL);
  test_view("part of the file", descriptor, 10, 50, NULL);
  test_view("beyond the end", descriptor, 10, FILE_SIZE, "file too short");
  interrupted = 1;
  test_view("interrupted", descriptor, 0, FILE_SIZE, NULL);
  broken = 1;
  test_view("error", descriptor, 0, FILE_SIZE, "read");

  (void)close(descriptor);
  object_file_remove(path);
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
