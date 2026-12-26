// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// The number that the next file gets: it grows if a file stays open.
static int lowest_free_descriptor(const char *path) {
  struct lookup result;
  int descriptor;

  memset(&result, 0, sizeof result);
  descriptor = stacktrail_open(path, lookup_on_error, &result, NULL);
  if (descriptor < 0) {
    check_that("open the program", 0);
    return -1;
  }
  (void)stacktrail_close(descriptor, lookup_on_error, &result);
  return descriptor;
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: the lookup functions of a library that knows no object
  //   file format, with every flag of the state.
  // Success criteria: stacktrail_syminfo() reports one error that names the
  //   reason; stacktrail_pcinfo() calls back once, without a file, a line
  //   or a function name, and without an error.
  // Why it matters: a program that is ported to a new system still gets the
  //   addresses of a backtrace, and no crash.
  struct object_file file = {.size = 0};
  struct lookup result;
  char path[1024];
  int descriptor;

  object_file_path(path, sizeof path, argv[0]);
  object_file_pad(&file, 256);
  descriptor = lowest_free_descriptor(argv[0]);

  for (int flags = 0; flags <= FILE_FLAGS_MAX; ++flags) {
    object_file_set_flags(flags);
    result = object_file_syminfo(&file, path, 0x1000);
    check_error("syminfo", &result, "unknown executable format");
    result = object_file_pcinfo(&file, path, 0x1000);
    check_frame("pcinfo", &result, 0, 1, "", 0, "");
  }
  check_that("every file is closed",
             lowest_free_descriptor(argv[0]) == descriptor);

  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
