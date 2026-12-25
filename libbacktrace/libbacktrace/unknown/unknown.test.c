// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libbacktrace/testing/object_file.h>
#include <libbacktrace/testing/testlib.h>

#include <stdint.h>
#include <stdlib.h>

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: the lookup functions of a library that knows no object
  //   file format, with every flag of the state.
  // Success criteria: backtrace_syminfo() reports one error that names the
  //   reason; backtrace_pcinfo() calls back once, without a file, a line
  //   or a function name, and without an error.
  // Why it matters: a program that is ported to a new system still gets the
  //   addresses of a backtrace, and no crash.
  struct object_file file = {.size = 0};
  struct lookup result;
  char path[1024];

  object_file_path(path, sizeof path, argv[0]);
  object_file_pad(&file, 256);

  for (int flags = 0; flags <= TEST_FLAGS_MAX; ++flags) {
    object_file_set_flags(flags);
    result = object_file_syminfo(&file, path, 0x1000);
    check_error("syminfo", &result, "unknown executable format");
    result = object_file_pcinfo(&file, path, 0x1000);
    check_frame("pcinfo", &result, 0, 1, "", 0, "");
  }

  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
