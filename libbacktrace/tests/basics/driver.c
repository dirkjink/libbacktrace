// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// Black-box test: uses only the public API, exactly as a consumer would.
#include <libbacktrace/backtrace.h>
#include <libbacktrace/backtrace_supported.h>
#include <libbacktrace/version.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct frame {
  int count;
  int line;
  int errors;
  char function[64];
  char file[256];
};

static void on_error(void *data, const char *message, int error_number) {
  struct frame *frame = data;
  ++frame->errors;
  (void)fprintf(stderr, "error: %s (%d)\n", message, error_number);
}

// Keeps the innermost frame and stops there.
static int on_frame(void *data, uintptr_t pc, const char *file, int line,
                    const char *function) {
  struct frame *frame = data;
  (void)pc;
  ++frame->count;
  frame->line = line;
  (void)snprintf(frame->file, sizeof frame->file, "%s",
                 file == NULL ? "" : file);
  (void)snprintf(frame->function, sizeof frame->function, "%s",
                 function == NULL ? "" : function);
  return 7;
}

int main(int argc, char **argv) {
  // What is tested: the public API as a consumer sees it: a state for the
  //   running program, backtrace_full(), and the generated headers, linked
  //   as backtrace::backtrace.
  // Success criteria: the innermost frame is main() in driver.c at the line
  //   of the call, the value the callback returns comes back, no error is
  //   reported, and LIBBACKTRACE_VERSION_STR consists of the three version
  //   macros.
  // Why it matters: it runs against the build tree and against the
  //   installation, static and shared, so it catches what the package
  //   forgets to install or export.
  char version[64];
  (void)argc;
  (void)snprintf(version, sizeof version, "%d.%d.%d",
                 LIBBACKTRACE_VERSION_MAJOR, LIBBACKTRACE_VERSION_MINOR,
                 LIBBACKTRACE_VERSION_PATCH);
  if (strcmp(version, LIBBACKTRACE_VERSION_STR) != 0) {
    return 1;
  }
#if BACKTRACE_SUPPORTED
  struct frame frame = {0};
  struct backtrace_state *state = backtrace_create_state(
      argv[0], BACKTRACE_SUPPORTS_THREADS, on_error, &frame);
  if (state == NULL) {
    return 2;
  }
  const int line = __LINE__ + 1;
  const int result = backtrace_full(state, 0, on_frame, on_error, &frame);
  const char *file = strstr(frame.file, "driver.c");
  if (result != 7 || frame.errors != 0 || frame.count != 1 ||
      frame.line != line || strcmp(frame.function, "main") != 0 ||
      file == NULL) {
    (void)fprintf(stderr, "got %s:%d %s, result %d, %d frames, %d errors\n",
                  frame.file, frame.line, frame.function, result, frame.count,
                  frame.errors);
    return 3;
  }
#else
  (void)argv;
  (void)on_error;
  (void)on_frame;
#endif
  return 0;
}
