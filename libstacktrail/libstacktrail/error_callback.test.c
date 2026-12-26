// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/testing/testlib.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static int full_callback(void *data ATTRIBUTE_UNUSED,
                         uintptr_t pc ATTRIBUTE_UNUSED,
                         const char *filename ATTRIBUTE_UNUSED,
                         int lineno ATTRIBUTE_UNUSED,
                         const char *function ATTRIBUTE_UNUSED) {
  return 0;
}

static int simple_callback(void *data ATTRIBUTE_UNUSED,
                           uintptr_t pc ATTRIBUTE_UNUSED) {
  return 0;
}

static void syminfo_callback(void *data ATTRIBUTE_UNUSED,
                             uintptr_t pc ATTRIBUTE_UNUSED,
                             const char *symname ATTRIBUTE_UNUSED,
                             uintptr_t symval ATTRIBUTE_UNUSED,
                             uintptr_t symsize ATTRIBUTE_UNUSED) {}

static void count_error(void *data, const char *message ATTRIBUTE_UNUSED,
                        int errnum ATTRIBUTE_UNUSED) {
  ++*(int *)data;
}

enum function { PCINFO, SYMINFO, FULL, SIMPLE, FUNCTION_COUNT };
static const char *const names[] = {"stacktrail_pcinfo", "stacktrail_syminfo",
                                    "stacktrail_full", "stacktrail_simple"};

// Call FUNCTION twice, the second time after the failure is known, with a
// state of its own: only the first call reads the file. Returns whether both
// return 0.
static int call_twice(enum function function, const char *path, int flags,
                      stacktrail_error_callback error_callback, void *data) {
  // Never the program of this test in place of the file.
  struct stacktrail_state *state = stacktrail_create_state(
      path, flags | STACKTRAIL_FLAG_FILE_ONLY, NULL, NULL);
  int results = 0;

  if (state == NULL) {
    fprintf(stderr, "stacktrail_create_state failed\n");
    exit(EXIT_FAILURE);
  }
  for (int call = 0; call < 2; ++call) {
    switch (function) {
      case PCINFO:
        results |=
            stacktrail_pcinfo(state, 1, full_callback, error_callback, data);
        break;
      case SYMINFO:
        // The result says only whether the file could be read.
        (void)stacktrail_syminfo(state, 1, syminfo_callback, error_callback,
                                 data);
        break;
      case FULL:
        results |=
            stacktrail_full(state, 0, full_callback, error_callback, data);
        break;
      case SIMPLE:
      default:
        // More frames than there are.
        results |= stacktrail_simple(state, 1 << 20, simple_callback,
                                     error_callback, data);
        break;
    }
  }
  return results == 0;
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: every public function that takes an error callback, with
  //   NULL for it, when an error occurs: an unsupported flag, an executable
  //   that is not an object file, and more frames to skip than there are.
  // Success criteria: stacktrail_create_state() returns NULL for the flag; with
  //   a callback, each of the other functions reports an error; without one,
  //   those that return the result of a callback return 0, on the first call
  //   and after the failure is known, and the program does not crash.
  // Why it matters: stacktrail.h allows NULL. A program that asks for no error
  //   messages must not crash because there is one.
  static const char zeros[256];
  char path[4096];
  FILE *file;
  int passed = 1;

  (void)snprintf(path, sizeof path, "%s.input", argv[0]);
  file = fopen(path, "wb");
  if (file == NULL || fwrite(zeros, 1, sizeof zeros, file) != sizeof zeros ||
      fclose(file) != 0) {
    perror(path);
    return EXIT_FAILURE;
  }

  if (stacktrail_create_state(NULL, 1 << 30, NULL, NULL) != NULL) {
    fprintf(stderr, "stacktrail_create_state accepted an unsupported flag\n");
    passed = 0;
  }

  for (int threaded = 0; threaded <= STACKTRAIL_SUPPORTS_THREADS; ++threaded) {
    for (int i = 0; i < FUNCTION_COUNT; ++i) {
      const enum function function = (enum function)i;
      // Without an object file format, the library does not look at the file.
      const int has_error =
          STACKTRAIL_SUPPORTED || (function != PCINFO && function != FULL);
      int errors = 0;

      (void)call_twice(function, path, threaded, count_error, &errors);
      if (errors == 0 && has_error) {
        fprintf(stderr, "%s reported no error\n", names[i]);
        passed = 0;
      }
      if (!call_twice(function, path, threaded, NULL, NULL)) {
        fprintf(stderr, "%s returned another value than 0\n", names[i]);
        passed = 0;
      }
    }
  }

  (void)remove(path);
  check_that("NULL error callback", passed);
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
