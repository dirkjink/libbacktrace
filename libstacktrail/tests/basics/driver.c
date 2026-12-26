// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// Black-box test: uses only the public API, exactly as a consumer would.
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/version.h>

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

static int on_address(void *data, uintptr_t pc) {
  *(uintptr_t *)data = pc;
  return 7;
}

static void on_symbol(void *data, uintptr_t pc, const char *name,
                      uintptr_t value, uintptr_t size) {
  struct frame *frame = data;
  (void)pc;
  (void)value;
  (void)size;
  ++frame->count;
  (void)snprintf(frame->function, sizeof frame->function, "%s",
                 name == NULL ? "" : name);
}

// The functions besides stacktrail_full(): the address of a frame, its line and
// its symbol, and a printed backtrace. Returns whether they work.
static int check_other_functions(struct stacktrail_state *state) {
  struct frame frame = {0};
  uintptr_t pc = 0;
  char text[64] = "";

  if (stacktrail_simple(state, 0, on_address, on_error, &pc) != 7 || pc == 0) {
    return 0;
  }
  if (stacktrail_pcinfo(state, pc, on_frame, on_error, &frame) != 7 ||
      frame.line == 0 || strstr(frame.file, "driver.c") == NULL) {
    return 0;
  }
  frame.count = 0;
  if (stacktrail_syminfo(state, pc, on_symbol, on_error, &frame) != 1 ||
      frame.count != 1 || frame.errors != 0) {
    return 0;
  }
  FILE *file = tmpfile();
  if (file == NULL) {
    return 0;
  }
  stacktrail_print(state, 0, file);
  const int printed =
      fseek(file, 0, SEEK_SET) == 0 && fgets(text, sizeof text, file) != NULL;
  (void)fclose(file);
  return printed && strncmp(text, "    #0 0x", 9) == 0;
}

int main(int argc, char **argv) {
  // What is tested: the public API as a consumer sees it: a state for the
  //   running program, all functions that use it, and the generated headers,
  //   linked as stacktrail::stacktrail.
  // Success criteria: the innermost frame is main() in driver.c at the line
  //   of the call, the value the callback returns comes back, no error is
  //   reported, the other functions give an address, its line and symbol, and
  //   text, and LIBSTACKTRAIL_VERSION_STR consists of the three version macros.
  // Why it matters: it runs against the build tree and against the
  //   installation, static and shared, so it catches what the package
  //   forgets to install or export.
  char version[64];
  (void)argc;
  (void)snprintf(version, sizeof version, "%d.%d.%d",
                 LIBSTACKTRAIL_VERSION_MAJOR, LIBSTACKTRAIL_VERSION_MINOR,
                 LIBSTACKTRAIL_VERSION_PATCH);
  if (strcmp(version, LIBSTACKTRAIL_VERSION_STR) != 0) {
    return 1;
  }
#if STACKTRAIL_SUPPORTED
  struct frame frame = {0};
  struct stacktrail_state *state = stacktrail_create_state(
      argv[0], STACKTRAIL_SUPPORTS_THREADS, on_error, &frame);
  if (state == NULL) {
    return 2;
  }
  const int line = __LINE__ + 1;
  const int result = stacktrail_full(state, 0, on_frame, on_error, &frame);
  const char *file = strstr(frame.file, "driver.c");
  if (result != 7 || frame.errors != 0 || frame.count != 1 ||
      frame.line != line || strcmp(frame.function, "main") != 0 ||
      file == NULL) {
    (void)fprintf(stderr, "got %s:%d %s, result %d, %d frames, %d errors\n",
                  frame.file, frame.line, frame.function, result, frame.count,
                  frame.errors);
    return 3;
  }
  if (!check_other_functions(state)) {
    return 4;
  }
#else
  (void)argv;
  (void)on_error;
  (void)on_frame;
  (void)check_other_functions;
#endif
  return 0;
}
