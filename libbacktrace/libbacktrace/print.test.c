// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libbacktrace/backtrace.h>
#include <libbacktrace/backtrace_supported.h>
#include <libbacktrace/private/config.h>
#include <libbacktrace/private/internal.h>
#include <libbacktrace/testing/object_file.h>
#include <libbacktrace/testing/testlib.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Print a backtrace with TEST_STATE to a file, and read it into TEXT.
static size_t __attribute__((noinline)) ATTRIBUTE_NOIPA print_to_text(
    struct backtrace_state *test_state, int skip, char *text, size_t size) {
  FILE *file = tmpfile();
  size_t length;

  if (file == NULL) {
    perror("tmpfile");
    exit(EXIT_FAILURE);
  }
  backtrace_print(test_state, skip, file);
  if (fseek(file, 0, SEEK_SET) != 0) {
    perror("fseek");
    exit(EXIT_FAILURE);
  }
  length = fread(text, 1, size - 1, file);
  text[length] = '\0';
  (void)fclose(file);
  return length;
}

static int ignore_frame(void *data ATTRIBUTE_UNUSED,
                        uintptr_t pc ATTRIBUTE_UNUSED,
                        const char *filename ATTRIBUTE_UNUSED,
                        int line ATTRIBUTE_UNUSED,
                        const char *function ATTRIBUTE_UNUSED) {
  return 0;
}

// Readers of the debug information that know no address: once with a symbol,
// once without.
static int no_line(struct backtrace_state *test_state ATTRIBUTE_UNUSED,
                   uintptr_t pc, backtrace_full_callback callback,
                   backtrace_error_callback error_callback ATTRIBUTE_UNUSED,
                   void *data) {
  return callback(data, pc, NULL, 0, NULL);
}

static void one_symbol(struct backtrace_state *test_state ATTRIBUTE_UNUSED,
                       uintptr_t address, backtrace_syminfo_callback callback,
                       backtrace_error_callback error_callback ATTRIBUTE_UNUSED,
                       void *data) {
  callback(data, address, "a_symbol", address - 0x12, 0x100);
}

static void no_symbol(struct backtrace_state *test_state ATTRIBUTE_UNUSED,
                      uintptr_t address, backtrace_syminfo_callback callback,
                      backtrace_error_callback error_callback ATTRIBUTE_UNUSED,
                      void *data) {
  callback(data, address, NULL, 0, 0);
}

static void symbol_error(struct backtrace_state *test_state ATTRIBUTE_UNUSED,
                         uintptr_t address ATTRIBUTE_UNUSED,
                         backtrace_syminfo_callback callback ATTRIBUTE_UNUSED,
                         backtrace_error_callback error_callback, void *data) {
  error_callback(data, "expected message of the test", 2);
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: backtrace_print() with the debug information of this
  //   program, and with addresses of which only a symbol, or nothing, is
  //   known.
  // Success criteria: the innermost frame has the name of its function and
  //   this file, and is missing if it is skipped; a symbol is printed with
  //   the offset of the address; an unknown address with question marks;
  //   an error goes to the standard error output and not into the file.
  // Why it matters: backtrace_print() is the shortest way to a backtrace,
  //   and what a user sends with an error report.
  static char text[65536];
  struct backtrace_state *test_state = backtrace_create_state(
      argv[0], BACKTRACE_SUPPORTS_THREADS, error_callback_create, NULL);

  if (test_state == NULL) {
    return EXIT_FAILURE;
  }
  (void)print_to_text(test_state, 0, text, sizeof text);
  check_that("the innermost function",
             strncmp(text, "0x", 2) == 0 &&
                 strstr(text, " print_to_text\n\t") != NULL);
  check_that("its file", strstr(text, "print.test.c:") != NULL);
  check_that("the function main", strstr(text, " main\n\t") != NULL);
  (void)print_to_text(test_state, 1, text, sizeof text);
  check_that("the innermost function is skipped",
             strstr(text, " print_to_text\n") == NULL &&
                 strstr(text, " main\n\t") != NULL);

  test_state = backtrace_create_state(argv[0], 0, error_callback_create, NULL);
  if (test_state == NULL) {
    return EXIT_FAILURE;
  }
  // Initialize it, then replace the readers.
  (void)backtrace_pcinfo(test_state, 1, ignore_frame, error_callback_create,
                         NULL);
  test_state->fileline_fn = no_line;
  test_state->syminfo_fn = one_symbol;
  (void)print_to_text(test_state, 0, text, sizeof text);
  check_that("an address with a symbol",
             strstr(text, " ???\n\ta_symbol+0x12:0\n") != NULL);
  test_state->syminfo_fn = no_symbol;
  (void)print_to_text(test_state, 0, text, sizeof text);
  check_that("an unknown address", strstr(text, " ???\n\t???:0\n") != NULL);
  test_state->syminfo_fn = symbol_error;
  check_that("an error does not go into the file",
             print_to_text(test_state, 0, text, sizeof text) == 0);
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
