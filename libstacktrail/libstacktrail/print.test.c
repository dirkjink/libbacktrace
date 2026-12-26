// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// Whether print_to_text() calls stacktrail_print_demangled(), and with which
// demangler.
static int with_demangler;
static stacktrail_demangle_callback demangle_names;

// Puts "<name>" into the buffer DATA, which is used for every name, and leaves
// the function main as it is.
enum { NAME_SIZE = 256 };
static const char *put_in_brackets(void *data, const char *name) {
  char *const buffer = data;
  if (strcmp(name, "main") == 0) {
    return NULL;
  }
  (void)snprintf(buffer, NAME_SIZE, "<%s>", name);
  return buffer;
}

// Print a backtrace with TEST_STATE to a file, and read it into TEXT.
static size_t __attribute__((noinline)) ATTRIBUTE_NOIPA print_to_text(
    struct stacktrail_state *test_state, int skip, char *text, size_t size) {
  FILE *file = tmpfile();
  size_t length;

  if (file == NULL) {
    perror("tmpfile");
    exit(EXIT_FAILURE);
  }
  if (!with_demangler) {
    stacktrail_print(test_state, skip, file);
  } else {
    char name[NAME_SIZE];
    stacktrail_print_demangled(test_state, skip, file, demangle_names, name);
  }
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
static size_t print_errors_to_text(struct stacktrail_state *test_state,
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
// stacktrail_moredata if the state asks for it.
static struct stacktrail_moredata more_for(void *data) {
  const struct stacktrail_moredata more = {
      .stacktrail_version = STACKTRAIL_MOREDATA_VERSION,
      .stacktrail_data = data};
  return more;
}

static int no_line(struct stacktrail_state *test_state, uintptr_t pc,
                   stacktrail_full_callback callback,
                   stacktrail_error_callback error_callback ATTRIBUTE_UNUSED,
                   void *data) {
  struct stacktrail_moredata more = more_for(data);
  return callback(test_state->moredata ? &more : data, pc, NULL, 0, NULL);
}

// The highest addresses, which need all digits: one with a line.
enum { BELOW_END = 0xf };
static const uintptr_t high_address = UINTPTR_MAX - BELOW_END;

static int high_line(struct stacktrail_state *test_state,
                     uintptr_t pc ATTRIBUTE_UNUSED,
                     stacktrail_full_callback callback,
                     stacktrail_error_callback error_callback ATTRIBUTE_UNUSED,
                     void *data) {
  struct stacktrail_moredata more = more_for(data);
  return callback(test_state->moredata ? &more : data, high_address, "high.c",
                  7, "high");
}

// The same address with a symbol, which starts at 0x10.
static int high_symbol(
    struct stacktrail_state *test_state, uintptr_t address ATTRIBUTE_UNUSED,
    stacktrail_syminfo_callback callback,
    stacktrail_error_callback error_callback ATTRIBUTE_UNUSED, void *data) {
  struct stacktrail_moredata more = more_for(data);
  callback(test_state->moredata ? &more : data, high_address, "low", 0x10,
           high_address);
  return 1;
}

static int one_symbol(struct stacktrail_state *test_state, uintptr_t address,
                      stacktrail_syminfo_callback callback,
                      stacktrail_error_callback error_callback ATTRIBUTE_UNUSED,
                      void *data) {
  struct stacktrail_moredata more = more_for(data);
  callback(test_state->moredata ? &more : data, address, "a_symbol",
           address - 0x12, 0x100);
  return 1;
}

static int no_symbol(struct stacktrail_state *test_state, uintptr_t address,
                     stacktrail_syminfo_callback callback,
                     stacktrail_error_callback error_callback ATTRIBUTE_UNUSED,
                     void *data) {
  struct stacktrail_moredata more = more_for(data);
  callback(test_state->moredata ? &more : data, address, NULL, 0, 0);
  return 1;
}

static int symbol_error(struct stacktrail_state *test_state ATTRIBUTE_UNUSED,
                        uintptr_t address ATTRIBUTE_UNUSED,
                        stacktrail_syminfo_callback callback ATTRIBUTE_UNUSED,
                        stacktrail_error_callback error_callback, void *data) {
  error_callback(data, "expected message of the test", 2);
  return 0;
}

// A reader that knows the file and maybe the function, but no line.
static const char *function_without_line;

static int no_line_in_file(
    struct stacktrail_state *test_state, uintptr_t pc,
    stacktrail_full_callback callback,
    stacktrail_error_callback error_callback ATTRIBUTE_UNUSED, void *data) {
  struct stacktrail_moredata more = more_for(data);
  return callback(test_state->moredata ? &more : data, pc, "a_file.c", 0,
                  function_without_line);
}

// The readers of TEST_STATE are replaced afterwards.
static void test_line_0(struct stacktrail_state *test_state) {
  static const struct {
    const char *test;
    const char *function;
    syminfo symbols;
    const char *expected;
  } cases[] = {
      {"no line, but the symbol", "a_symbol", one_symbol,
       " in a_symbol+0x12 ("},
      {"no line and no function", NULL, one_symbol, " in a_symbol+0x12 ("},
      {"no line of an inlined function", "inlined", one_symbol,
       " in inlined a_file.c:0\n"},
      {"no line and no symbol", "a_symbol", no_symbol,
       " in a_symbol a_file.c:0\n"},
      {"no line and an error", NULL, symbol_error, " in ??? a_file.c:0\n"}};
  static char text[65536];

  test_state->fileline_fn = no_line_in_file;
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
    function_without_line = cases[i].function;
    test_state->syminfo_fn = cases[i].symbols;
    (void)print_to_text(test_state, 0, text, sizeof text);
    check_that(cases[i].test, strncmp(text, "    #0 0x", 9) == 0 &&
                                  strstr(text, cases[i].expected) != NULL &&
                                  strstr(text, "\n    #1 0x") != NULL);
  }
}

// Print the names with a demangler. The readers of TEST_STATE are replaced
// afterwards.
static void test_demangled(struct stacktrail_state *test_state) {
  static char text[65536];

  with_demangler = 1;
  (void)print_to_text(test_state, 0, text, sizeof text);
  check_that("NULL as the demangler",
             strncmp(text, "    #0 0x", 9) == 0 &&
                 strstr(text, " in print_to_text ") != NULL);
  demangle_names = put_in_brackets;
  (void)print_to_text(test_state, 0, text, sizeof text);
  check_that("the innermost function with a demangler",
             strncmp(text, "    #0 0x", 9) == 0 &&
                 strstr(text, " in <print_to_text> ") != NULL &&
                 strstr(text, "stacktrail_print") == NULL);
  check_that("a name that the demangler does not change",
             strstr(text, " in main ") != NULL);
  (void)print_to_text(test_state, 1, text, sizeof text);
  check_that("the innermost function is skipped with a demangler",
             strncmp(text, "    #0 0x", 9) == 0 &&
                 strstr(text, "print_to_text") == NULL &&
                 strstr(text, " in main ") != NULL);
  test_state->fileline_fn = no_line;
  test_state->syminfo_fn = one_symbol;
  (void)print_to_text(test_state, 0, text, sizeof text);
  check_that("a symbol with a demangler",
             strstr(text, " in <a_symbol>+0x12 (") != NULL);
  test_state->syminfo_fn = no_symbol;
  (void)print_to_text(test_state, 0, text, sizeof text);
  check_that("no name for the demangler",
             strstr(text, " in ??? (") != NULL && strstr(text, "<") == NULL);
  demangle_names = NULL;
  with_demangler = 0;
}

// Print with a state that has FLAGS.
static void test_flags(const char *program, int flags) {
  static char text[65536];
  char high[(2 * sizeof high_address) + 1];
  char expected[128];
  struct stacktrail_state *test_state =
      stacktrail_create_state(program, flags, error_callback_create, NULL);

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
  test_demangled(test_state);
  test_line_0(test_state);
  test_state->fileline_fn = no_line;
  test_state->syminfo_fn = one_symbol;
  (void)print_to_text(test_state, 0, text, sizeof text);
  check_that("an address with a symbol",
             strstr(text, " in a_symbol+0x12 (") != NULL);
  check_that("its module", strstr(text, "print.test") != NULL &&
                               strstr(text, "+0x") != NULL &&
                               strstr(text, ")\n") != NULL);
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
  check_that("an unknown address", strstr(text, " in ??? (") != NULL);
  test_state->syminfo_fn = symbol_error;
  check_that("an error does not go into the file",
             print_to_text(test_state, 0, text, sizeof text) == 0);
  (void)print_errors_to_text(test_state, text, sizeof text);
  check_that(
      "an error goes to the standard error output",
      strstr(text, "libstacktrail: expected message of the test: ") != NULL);
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: stacktrail_print(), and stacktrail_print_demangled() with
  //   a demangler and without one, with the debug information of this program,
  //   and with addresses of which only a symbol, a file without a line, or
  //   nothing, is known, for each combination of the flags of the state.
  // Success criteria: each frame is one line with its number; the innermost
  //   one has the name of its function and this file, and is missing if it is
  //   skipped; the end marker of the stack is not printed; a symbol is printed
  //   with the offset of the address, both in full, also instead of a file
  //   without a line, unless the function is another one; an unknown address
  //   with question marks; both with the module, if the address is in one; the
  //   demangler gets every name, and what it returns is printed, or the name
  //   itself if that is NULL; an error goes to the standard error output and
  //   not into the file.
  // Why it matters: stacktrail_print() is the shortest way to a backtrace,
  //   and what a user sends with an error report.
  for (int flags = 0; flags <= TEST_FLAGS_MAX; ++flags) {
    test_flags(argv[0], flags);
  }
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
