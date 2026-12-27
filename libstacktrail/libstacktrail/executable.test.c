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

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { DESCRIPTOR = 1000, NAMES_MAX = 16, ADDRESS = 0x1000 };

// The file that exists, if any, and whether opening the first one fails for
// another reason than that it does not exist.
static const char *existing;
static int is_forbidden;
// Why the other files count as not existing.
static int missing_errno = ENOENT;
// The last errno value that the library reported.
static int reported_errno;

// The names that the library asked for, as long as PATH_MAX on Linux.
static char names[NAMES_MAX][4096];
static int names_count;

static int fake_open(const char *filename,
                     stacktrail_error_callback error_callback, void *data,
                     int *does_not_exist) {
  if (names_count < NAMES_MAX) {
    (void)snprintf(names[names_count], sizeof names[0], "%s", filename);
    ++names_count;
  }
  *does_not_exist = 0;
  if (is_forbidden) {
    error_callback(data, filename, EACCES);
    return -1;
  }
  if (existing != NULL && strcmp(filename, existing) == 0) {
    return DESCRIPTOR;
  }
  *does_not_exist = missing_errno;
  return -1;
}

static int fake_fileline(
    struct stacktrail_state *file_state ATTRIBUTE_UNUSED, uintptr_t pc,
    stacktrail_full_callback callback,
    stacktrail_error_callback error_callback ATTRIBUTE_UNUSED, void *data) {
  return callback(data, pc, "found.c", 1, "found");
}

#ifdef HAVE_WINDOWS_H

// The file of the running program does not exist.
static int fake_open_module(
    struct stacktrail_state *file_state ATTRIBUTE_UNUSED, void *module,
    stacktrail_error_callback error_callback ATTRIBUTE_UNUSED,
    void *data ATTRIBUTE_UNUSED, int *does_not_exist) {
  check_that("the program is asked for", module == NULL);
  *does_not_exist = ENOENT;
  return -1;
}

#endif

static int fake_initialize(
    struct stacktrail_state *file_state ATTRIBUTE_UNUSED, const char *filename,
    int descriptor, stacktrail_error_callback error_callback ATTRIBUTE_UNUSED,
    void *data ATTRIBUTE_UNUSED, fileline *fileline_fn) {
  check_that("the file that was opened is read",
             descriptor == DESCRIPTOR && strcmp(filename, existing) == 0);
  *fileline_fn = fake_fileline;
  return 1;
}

// Exercise the OpenBSD interface even where the host lacks it.
#ifdef PATH_MAX
#  ifndef HAVE_GETEXECPATH
#    define HAVE_GETEXECPATH 1
#  endif
static int path_calls;
static const char *program_path;

static int fake_getexecpath(char *buf, size_t size) {
  ++path_calls;
  if (program_path == NULL || strlen(program_path) >= size) {
    return -1;
  }
  memcpy(buf, program_path, strlen(program_path) + 1);
  return 0;
}
#  define getexecpath fake_getexecpath
#endif

// All headers are included above, so that only the code calls the replacements.
#define stacktrail_open fake_open
#define stacktrail_open_module fake_open_module
#define stacktrail_initialize fake_initialize
// The same code with the functions replaced.
// NOLINTNEXTLINE(bugprone-suspicious-include)
#include <libstacktrail/fileline.c>
#undef stacktrail_open
#undef stacktrail_open_module
#undef stacktrail_initialize
#ifdef PATH_MAX
#  undef getexecpath
#endif

static void on_file_error(void *data, const char *message, int errnum) {
  reported_errno = errnum;
  lookup_on_error(data, message, errnum);
}

// Look an address up in a new state for the program FILENAME.
static struct lookup look_up(const char *filename, int flags) {
  struct lookup result;
  struct stacktrail_state *file_state;

  memset(&result, 0, sizeof result);
  names_count = 0;
  file_state =
      stacktrail_create_state(filename, flags, lookup_on_error, &result);
  if (file_state == NULL) {
    check_that("create a state", 0);
    return result;
  }
  (void)stacktrail_pcinfo(file_state, ADDRESS, lookup_on_frame, on_file_error,
                          &result);
  return result;
}

// The position of NAME among the names that were asked for, or -1.
static int position_of(const char *name) {
  for (int i = 0; i < names_count; ++i) {
    if (strcmp(names[i], name) == 0) {
      return i;
    }
  }
  return -1;
}

static void test_search(int threaded) {
  char object_name[64];
  struct lookup result;

  (void)snprintf(object_name, sizeof object_name, "/proc/%ld/object/a.out",
                 (long)getpid());

  existing = NULL;
  result = look_up("missing", threaded);
  check_error("no file, with a name", &result, "missing");
  check_that("the given name comes first", position_of("missing") == 0);
  check_that(
      "then the names of Linux, FreeBSD and Solaris",
      position_of("/proc/self/exe") > 0 &&
          position_of("/proc/curproc/file") > position_of("/proc/self/exe") &&
          position_of(object_name) > position_of("/proc/curproc/file"));

  result = look_up(NULL, threaded);
  check_error("no file, without a name", &result,
              "could not find executable to open");

  existing = object_name;
  result = look_up("missing", threaded);
  check_frame("a later name exists", &result, 0, 1, "found.c", 1, "found");
  check_that("the search ends there",
             position_of(object_name) == names_count - 1);

  result = look_up("missing", threaded | STACKTRAIL_FLAG_FILE_ONLY);
  check_error("only the given file", &result, "missing");
  check_that("no other name is tried for a single file", names_count == 1);

  check_that("a missing file has ENOENT", reported_errno == ENOENT);

  existing = NULL;
  missing_errno = EACCES;
  result = look_up("unreadable", threaded | STACKTRAIL_FLAG_FILE_ONLY);
  check_error("a file without permission", &result, "unreadable");
  check_that("a file without permission has EACCES", reported_errno == EACCES);
  missing_errno = ENOENT;

  is_forbidden = 1;
  result = look_up("forbidden", threaded);
  check_error("a file that cannot be opened", &result, "forbidden");
  check_that("no other file is tried", names_count == 1);
  is_forbidden = 0;
}

#ifdef PATH_MAX
static void test_program_path(int threaded) {
  struct lookup result;

  program_path = "/program";
  existing = program_path;
  path_calls = 0;
  result = look_up(NULL, threaded);
  check_frame("the system's executable path", &result, 0, 1, "found.c", 1,
              "found");
  check_that("the program needs no procfs",
             path_calls == 1 && position_of("/proc/self/exe") < 0);

  path_calls = 0;
  existing = "given";
  result = look_up("given", threaded);
  check_that("a working explicit name wins",
             result.calls == 1 && path_calls == 0);
  result = look_up("other", threaded | STACKTRAIL_FLAG_FILE_ONLY);
  check_that("no executable query for a single file",
             result.errors == 1 && path_calls == 0);

  existing = "/proc/self/exe";
  result = look_up(NULL, threaded);
  check_that("a path that cannot be opened does not stop the search",
             result.calls == 1 && position_of(program_path) >= 0);
  program_path = NULL;
  result = look_up(NULL, threaded);
  check_that("a failed path query does not stop the search",
             result.calls == 1 && path_calls == 2);
  existing = NULL;
}
#endif

#ifdef PROGRAM_MIB
static void test_sysctl(const char *program) {
  char path[PATH_MAX];
  const int descriptor =
      stacktrail_open(program, error_callback_create, NULL, NULL);

  check_that("the kernel names this executable",
             descriptor >= 0 && sysctl_exec_name(path, sizeof path) != NULL &&
                 stacktrail_same_file(descriptor, path));
  if (descriptor >= 0) {
    stacktrail_close(descriptor, error_callback_create, NULL);
  }
  check_that("a short sysctl result is unusable",
             sysctl_exec_name(path, 1) == NULL);
}
#endif

static int failing_syminfo(
    struct stacktrail_state *file_state ATTRIBUTE_UNUSED,
    uintptr_t pc ATTRIBUTE_UNUSED,
    stacktrail_syminfo_callback callback ATTRIBUTE_UNUSED,
    stacktrail_error_callback error_callback, void *data) {
  error_callback(data, "symbol lookup failed", 0);
  return 0;
}

static int no_symbols(struct stacktrail_state *file_state ATTRIBUTE_UNUSED,
                      uintptr_t pc ATTRIBUTE_UNUSED,
                      stacktrail_syminfo_callback callback ATTRIBUTE_UNUSED,
                      stacktrail_error_callback error_callback ATTRIBUTE_UNUSED,
                      void *data ATTRIBUTE_UNUSED) {
  check_that("the function for no symbols is not called", 0);
  return 0;
}

static void test_symbol_errors(int threaded) {
  struct lookup result;
  struct stacktrail_state *file_state;

  memset(&result, 0, sizeof result);
  file_state =
      stacktrail_create_state(NULL, threaded, lookup_on_error, &result);
  if (file_state == NULL) {
    check_that("create a state", 0);
    return;
  }
  file_state->syminfo_fn = failing_syminfo;
  (void)stacktrail_symbol_fileline(file_state, ADDRESS, no_symbols, "no data",
                                   lookup_on_frame, lookup_on_error, &result);
  check_error("error of the symbol table", &result, "symbol lookup failed");

  memset(&result, 0, sizeof result);
  file_state->syminfo_fn = no_symbols;
  (void)stacktrail_symbol_fileline(file_state, ADDRESS, no_symbols, "no data",
                                   lookup_on_frame, lookup_on_error, &result);
  check_error("no symbol table", &result, "no data");
}

int main(int argc ATTRIBUTE_UNUSED, char **argv ATTRIBUTE_UNUSED) {
  // What is tested: the search for the file of the program, with a function
  //   in place of stacktrail_open() that decides which files exist; and an
  //   error of the symbol table during a lookup of a line.
  // Success criteria: the given name is tried first, then those of the
  //   systems, including getexecpath before procfs, until one exists.
  //   A BSD kernel that has the pathname query identifies this program.
  //   If no candidate exists, one error names the file and says whether
  //   it is missing or must not be read. A
  //   file that exists but cannot be opened ends the search with its error;
  //   with a state for a single file, only the given name is tried.
  //   An error of the symbol table reaches the caller, with the data of the
  //   caller.
  // Why it matters: on Linux /proc/self/exe always exists, so no other test
  //   gets further; without it, as in some containers, a program must get an
  //   error and not wrong names.
#ifdef PROGRAM_MIB
  test_sysctl(argv[0]);
#endif
  for (int threaded = 0; threaded <= STACKTRAIL_SUPPORTS_THREADS; ++threaded) {
    test_search(threaded);
#ifdef PATH_MAX
    test_program_path(threaded);
#endif
    test_symbol_errors(threaded);
  }
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
