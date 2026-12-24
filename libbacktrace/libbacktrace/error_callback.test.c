// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libbacktrace/backtrace.h>
#include <libbacktrace/backtrace_supported.h>
#include <libbacktrace/private/config.h>
#include <libbacktrace/private/internal.h>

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

// A state of its own for each call: only the first call reads the file.
static struct backtrace_state *create_state(const char *path, int flags) {
  struct backtrace_state *state =
      backtrace_create_state(path, flags, NULL, NULL);

  if (state == NULL) {
    fprintf(stderr, "backtrace_create_state failed\n");
    exit(EXIT_FAILURE);
  }
  return state;
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: every public function that takes an error callback, with
  //   NULL for it, when an error occurs: an unsupported flag, and an
  //   executable that is not an object file.
  // Success criteria: backtrace_create_state() returns NULL for the flag, the
  //   functions that return the result of a callback return 0, on the first
  //   call and after the failure is
  //   known, and the program does not crash.
  // Why it matters: backtrace.h allows NULL. A program that asks for no error
  //   messages must not crash because there is one.
  static const char zeros[256];
  struct backtrace_state *state;
  char path[4096];
  FILE *file;
  int failures = 0;

  (void)snprintf(path, sizeof path, "%s.input", argv[0]);
  file = fopen(path, "wb");
  if (file == NULL || fwrite(zeros, 1, sizeof zeros, file) != sizeof zeros ||
      fclose(file) != 0) {
    perror(path);
    return EXIT_FAILURE;
  }

  if (backtrace_create_state(NULL, 1 << 30, NULL, NULL) != NULL) {
    fprintf(stderr, "backtrace_create_state accepted an unsupported flag\n");
    ++failures;
  }

  for (int threaded = 0; threaded <= BACKTRACE_SUPPORTS_THREADS; ++threaded) {
    state = create_state(path, threaded);
    for (int call = 0; call < 2; ++call) {
      failures += backtrace_pcinfo(state, 1, full_callback, NULL, NULL) != 0;
    }
    state = create_state(path, threaded);
    for (int call = 0; call < 2; ++call) {
      // Not checked: a library without an object file format returns 1.
      (void)backtrace_syminfo(state, 1, syminfo_callback, NULL, NULL);
    }
    state = create_state(path, threaded);
    for (int call = 0; call < 2; ++call) {
      failures += backtrace_full(state, 0, full_callback, NULL, NULL) != 0;
      failures += backtrace_simple(state, 0, simple_callback, NULL, NULL) != 0;
    }
  }

  (void)remove(path);
  printf("%s: NULL error callback\n", failures ? "FAIL" : "PASS");
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
