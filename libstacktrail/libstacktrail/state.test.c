// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/private/platform_config.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// AddressSanitizer keeps freed memory for a while.
#ifdef __has_feature
#  if __has_feature(address_sanitizer)
#    define IS_ADDRESS_SANITIZED 1
#  endif
#elif defined(__SANITIZE_ADDRESS__)
#  define IS_ADDRESS_SANITIZED 1
#endif
#ifndef IS_ADDRESS_SANITIZED
#  define IS_ADDRESS_SANITIZED 0
#endif

// The size of the address space in pages, or 0 if the system does not tell.
static unsigned long pages_in_use(void) {
  FILE *const stream = fopen("/proc/self/statm", "r");
  char line[64] = "";

  if (stream == NULL) {
    return 0;
  }
  if (fgets(line, sizeof line, stream) == NULL) {
    line[0] = '\0';
  }
  (void)fclose(stream);
  return strtoul(line, NULL, 10);
}

enum { FLAGS_MAX = STACKTRAIL_SUPPORTS_THREADS ? 1 : 0 };

static void test_flags(void) {
  struct lookup result;

  memset(&result, 0, sizeof result);
  check_that(
      "no state with an unknown flag",
      stacktrail_create_state(NULL, 8, lookup_on_error, &result) == NULL);
  check_error("unknown flag", &result, "unsupported flag");
}

// The first lookup reports ERROR; later ones report only that there was one,
// because the state remembers that it could not read the file.
static void check_unreadable(const char *test, const char *path,
                             const char *error, int more_flags) {
  for (int flags = 0; flags <= FLAGS_MAX; ++flags) {
    struct lookup result;
    struct stacktrail_state *file_state;

    memset(&result, 0, sizeof result);
    file_state = stacktrail_create_state(path, flags | more_flags,
                                         lookup_on_error, &result);
    if (file_state == NULL) {
      check_that("create a state", 0);
      continue;
    }
    (void)stacktrail_pcinfo(file_state, 1, lookup_on_frame, lookup_on_error,
                            &result);
    check_error(test, &result, error);
    memset(&result, 0, sizeof result);
    (void)stacktrail_syminfo(file_state, 1, lookup_on_symbol, lookup_on_error,
                             &result);
    check_error("second lookup", &result, "failed to read executable");
  }
}

// A state for a single file never stands for the running program.
static void test_file_only(const char *path) {
  for (int flags = 0; flags <= FLAGS_MAX; ++flags) {
    const int file_flags = flags | STACKTRAIL_FLAG_FILE_ONLY;
    struct lookup result;
    struct stacktrail_state *file_state;

    memset(&result, 0, sizeof result);
    check_that("no state for a file without a name",
               stacktrail_create_state(NULL, file_flags, lookup_on_error,
                                       &result) == NULL);
    check_error("file without a name", &result, "requires its name");

    memset(&result, 0, sizeof result);
    file_state =
        stacktrail_create_state(path, file_flags, lookup_on_error, &result);
    if (file_state == NULL) {
      check_that("create a state for a file", 0);
      continue;
    }
    check_that("no stack trace for a file",
               stacktrail_full(file_state, 0, lookup_on_frame, lookup_on_error,
                               &result) == 0);
    check_error("stack trace for a file", &result, "no stack trace");
  }
  check_unreadable("missing file and no other", path, path,
                   STACKTRAIL_FLAG_FILE_ONLY);
}

// Create, use and free many states; the address space must not grow with them.
static void test_free(const char *program) {
  struct lookup result;
  struct stacktrail_state *file_state;

  memset(&result, 0, sizeof result);
  stacktrail_free_state(NULL, lookup_on_error, &result);
  check_that("free no state", result.errors == 0);
  file_state = stacktrail_create_state(program, 0, lookup_on_error, &result);
  stacktrail_free_state(file_state, lookup_on_error, &result);
  check_error("free the state of a program", &result, "single file");
  stacktrail_free_state(file_state, NULL, NULL);

  for (int flags = 0; flags <= FLAGS_MAX; ++flags) {
    enum { WARM_UP = 5, STATES = 200 };
    unsigned long before = 0;
    unsigned long after = 0;

    for (int i = 0; i < STATES; ++i) {
      memset(&result, 0, sizeof result);
      file_state = stacktrail_create_state(
          program, flags | STACKTRAIL_FLAG_FILE_ONLY, lookup_on_error, &result);
      (void)stacktrail_pcinfo(file_state, 1, lookup_on_frame, lookup_on_error,
                              &result);
      stacktrail_free_state(file_state, lookup_on_error, &result);
      after = pages_in_use();
      if (i == WARM_UP) {
        before = after;
      }
    }
    // Without /proc, both are 0.
    check_that("nothing is left of a freed state",
               after <= before + STATES || IS_ADDRESS_SANITIZED);
  }
}

static void test_files(const char *path) {
  const struct object_file empty = {.size = 0};
  char below[1100];
  struct lookup result;

  // Without the file, the system may still know which program runs.
  result = path_pcinfo(path, 1);
  check_that("missing file", result.calls + result.errors > 0);
  object_file_write(&empty, path);
#ifdef HAVE_MACH_O_DYLD_H
  // macOS names the files of the program and its libraries; the library reads
  // them, and not the file of the state.
  result = path_pcinfo(path, 1);
  check_that("empty file", result.calls + result.errors > 0);
#else
  check_unreadable("empty file", path, "file too short", 0);
#endif
  check_unreadable("empty file only", path, "file too short",
                   STACKTRAIL_FLAG_FILE_ONLY);
  if (!LIBSTACKTRAIL_IS(DOS_PATHS)) {
    // Windows reports a path below a file as a missing one.
    (void)snprintf(below, sizeof below, "%s/file", path);
    check_unreadable("path below a file", below, below, 0);
  }
  object_file_remove(path);
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: a state with an unknown flag, for files that cannot
  //   be read: a missing one, an empty one and one below a file, with and
  //   without support for threads; and states for a single file: without a
  //   name, for a missing and an empty file, and for a stack trace; and to
  //   free states.
  // Success criteria: each mistake is reported once, with its reason, and no
  //   callback for a frame or a symbol is called; for a missing file, and on
  //   macOS for an empty one, the library may read the program that runs
  //   instead, but not with a state for a single file. Many states for a file
  //   that are freed again do not use up the address space; the state of a
  //   program cannot be freed.
  // Why it matters: the name of the program that a caller passes may be
  //   wrong; an error report must then be possible all the same.
  char path[1024];

  object_file_path(path, sizeof path, argv[0]);
  test_flags();
  test_files(path);
  test_file_only(path);
  test_free(argv[0]);
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
