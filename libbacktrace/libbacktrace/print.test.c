// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libbacktrace/backtrace.h>
#include <libbacktrace/backtrace_supported.h>
#include <libbacktrace/private/config.h>
#include <libbacktrace/private/internal.h>
#include <libbacktrace/testing/object_file.h>
#include <libbacktrace/testing/testlib.h>

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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

// The same with the standard error output of the process.
static size_t print_errors_to_text(struct backtrace_state *test_state,
                                   char *text, size_t size) {
  static char output[65536];
  FILE *file = tmpfile();
  const int saved = dup(STDERR_FILENO);
  size_t length;

  if (file == NULL || saved < 0 || fflush(stderr) != 0 ||
      dup2(fileno(file), STDERR_FILENO) < 0) {
    perror("redirecting stderr");
    exit(EXIT_FAILURE);
  }
  (void)print_to_text(test_state, 0, output, sizeof output);
  if (fflush(stderr) != 0 || dup2(saved, STDERR_FILENO) < 0 ||
      fseek(file, 0, SEEK_SET) != 0) {
    perror("restoring stderr");
    exit(EXIT_FAILURE);
  }
  (void)close(saved);
  length = fread(text, 1, size - 1, file);
  text[length] = '\0';
  (void)fclose(file);
  return length;
}

// Readers of the debug information that know no address: once with a symbol,
// once without. Like the readers of the library, they pass a struct
// backtrace_moredata if the state asks for it.
static struct backtrace_moredata more_for(void *data) {
  const struct backtrace_moredata more = {
      .backtrace_version = BACKTRACE_MOREDATA_VERSION, .backtrace_data = data};
  return more;
}

static int no_line(struct backtrace_state *test_state, uintptr_t pc,
                   backtrace_full_callback callback,
                   backtrace_error_callback error_callback ATTRIBUTE_UNUSED,
                   void *data) {
  struct backtrace_moredata more = more_for(data);
  return callback(test_state->moredata ? &more : data, pc, NULL, 0, NULL);
}

// The highest addresses, which need all digits: one with a line.
enum { BELOW_END = 0xf };
static const uintptr_t high_address = UINTPTR_MAX - BELOW_END;

static int high_line(struct backtrace_state *test_state,
                     uintptr_t pc ATTRIBUTE_UNUSED,
                     backtrace_full_callback callback,
                     backtrace_error_callback error_callback ATTRIBUTE_UNUSED,
                     void *data) {
  struct backtrace_moredata more = more_for(data);
  return callback(test_state->moredata ? &more : data, high_address, "high.c",
                  7, "high");
}

// The same address with a symbol, which starts at 0x10.
static void high_symbol(
    struct backtrace_state *test_state, uintptr_t address ATTRIBUTE_UNUSED,
    backtrace_syminfo_callback callback,
    backtrace_error_callback error_callback ATTRIBUTE_UNUSED, void *data) {
  struct backtrace_moredata more = more_for(data);
  callback(test_state->moredata ? &more : data, high_address, "low", 0x10,
           high_address);
}

static void one_symbol(struct backtrace_state *test_state, uintptr_t address,
                       backtrace_syminfo_callback callback,
                       backtrace_error_callback error_callback ATTRIBUTE_UNUSED,
                       void *data) {
  struct backtrace_moredata more = more_for(data);
  callback(test_state->moredata ? &more : data, address, "a_symbol",
           address - 0x12, 0x100);
}

static void no_symbol(struct backtrace_state *test_state, uintptr_t address,
                      backtrace_syminfo_callback callback,
                      backtrace_error_callback error_callback ATTRIBUTE_UNUSED,
                      void *data) {
  struct backtrace_moredata more = more_for(data);
  callback(test_state->moredata ? &more : data, address, NULL, 0, 0);
}

static void symbol_error(struct backtrace_state *test_state ATTRIBUTE_UNUSED,
                         uintptr_t address ATTRIBUTE_UNUSED,
                         backtrace_syminfo_callback callback ATTRIBUTE_UNUSED,
                         backtrace_error_callback error_callback, void *data) {
  error_callback(data, "expected message of the test", 2);
}

// Print with a state that has FLAGS.
static void test_flags(const char *program, int flags) {
  static char text[65536];
  char high[(2 * sizeof high_address) + 1];
  char expected[128];
  struct backtrace_state *test_state =
      backtrace_create_state(program, flags, error_callback_create, NULL);

  if (test_state == NULL) {
    check_that("create a state", 0);
    return;
  }
  printf("flags %d\n", flags);
  (void)print_to_text(test_state, 0, text, sizeof text);
  check_that("the innermost function",
             strncmp(text, "    #0 0x", 9) == 0 &&
                 strstr(text, " in print_to_text ") != NULL);
  check_that("its file", strstr(text, "print.test.c:") != NULL);
  check_that("the function main", strstr(text, " in main ") != NULL);
  check_that("the frames are counted", strstr(text, "\n    #1 0x") != NULL);
  (void)snprintf(expected, sizeof expected, "0x%" PRIxPTR " ", UINTPTR_MAX);
  check_that("no end marker of the stack", strstr(text, expected) == NULL);
  (void)print_to_text(test_state, 1, text, sizeof text);
  check_that("the innermost function is skipped",
             strncmp(text, "    #0 0x", 9) == 0 &&
                 strstr(text, " in print_to_text ") == NULL &&
                 strstr(text, " in main ") != NULL);

  // The state is initialized now; replace the readers.
  test_state->fileline_fn = no_line;
  test_state->syminfo_fn = one_symbol;
  (void)print_to_text(test_state, 0, text, sizeof text);
  check_that("an address with a symbol",
             strstr(text, " in a_symbol+0x12\n") != NULL);
  memset(high, 'f', sizeof high - 1);
  high[sizeof high - 1] = '\0';
  high[sizeof high - 2] = '0';
  test_state->syminfo_fn = high_symbol;
  (void)print_to_text(test_state, 0, text, sizeof text);
  // The offset is 0x10 less.
  (void)snprintf(expected, sizeof expected, "    #0 0x%s in low+0x%.*se0\n",
                 high, (int)sizeof high - 3, high);
  check_that("all digits of an address and an offset",
             strncmp(text, expected, strlen(expected)) == 0);
  test_state->fileline_fn = high_line;
  (void)print_to_text(test_state, 0, text, sizeof text);
  (void)snprintf(expected, sizeof expected, "    #0 0x%s in high high.c:7\n",
                 high);
  check_that("all digits of an address with a line",
             strncmp(text, expected, strlen(expected)) == 0);
  test_state->fileline_fn = no_line;
  test_state->syminfo_fn = no_symbol;
  (void)print_to_text(test_state, 0, text, sizeof text);
  check_that("an unknown address", strstr(text, " in ???\n") != NULL);
  test_state->syminfo_fn = symbol_error;
  check_that("an error does not go into the file",
             print_to_text(test_state, 0, text, sizeof text) == 0);
  (void)print_errors_to_text(test_state, text, sizeof text);
  check_that(
      "an error goes to the standard error output",
      strstr(text, "libbacktrace: expected message of the test: ") != NULL);
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: backtrace_print() with the debug information of this
  //   program, and with addresses of which only a symbol, or nothing, is
  //   known, for each combination of the flags of the state.
  // Success criteria: each frame is one line with its number; the innermost
  //   one has the name of its function and this file, and is missing if it is
  //   skipped; the end marker of the stack is not printed; a symbol is printed
  //   with the offset of the address, both in full; an unknown address with
  //   question marks; an error goes to the standard error output and not into
  //   the file.
  // Why it matters: backtrace_print() is the shortest way to a backtrace,
  //   and what a user sends with an error report.
  for (int flags = 0; flags <= TEST_FLAGS_MAX; ++flags) {
    test_flags(argv[0], flags);
  }
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
