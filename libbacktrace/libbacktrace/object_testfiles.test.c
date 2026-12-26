// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// Look addresses up in the files of
// https://github.com/gimli-rs/object-testfiles and compare what the library
// reports with tests/data/object-testfiles/.
//
// Usage: <program> <directory of the files> <directory of the expected output>
//   <file>...
//
// The expected output of <file> is <file>.expected. Its lines "syminfo
// <address>" and "pcinfo <address>" are the lookups; the indented lines after
// each are the symbol, frames and errors it has to give. "#" starts a comment.

#include <libbacktrace/backtrace.h>
#include <libbacktrace/backtrace_supported.h>
#include <libbacktrace/private/config.h>
#include <libbacktrace/private/platform_config.h>
#include <libbacktrace/testing/testlib.h>

#include <inttypes.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef HAVE_DL_ITERATE_PHDR

#  include <link.h>

// The ELF reader is built with this name instead of dl_iterate_phdr(): the only
// module is the program, at the addresses of the file.
extern int libbacktrace_test_modules(int (*callback)(struct dl_phdr_info *,
                                                     size_t, void *),
                                     void *data);
int libbacktrace_test_modules(int (*callback)(struct dl_phdr_info *, size_t,
                                              void *),
                              void *data) {
  struct dl_phdr_info info;

  memset(&info, 0, sizeof info);
  info.dlpi_name = "";
  return callback(&info, sizeof info, data);
}

#endif  // defined(HAVE_DL_ITERATE_PHDR)

// The XCOFF reader is built with this name instead of loadquery().
extern int libbacktrace_test_loadquery(int flags, void *buffer,
                                       unsigned int length);
int libbacktrace_test_loadquery(int flags ATTRIBUTE_UNUSED,
                                void *buffer ATTRIBUTE_UNUSED,
                                unsigned int length ATTRIBUTE_UNUSED) {
  return -1;
}

enum { TEXT_SIZE = 65536, LINE_SIZE = 1024 };

struct text {
  char data[TEXT_SIZE];
  size_t size;
};

static struct text expected;
static struct text actual;

__attribute__((__format__(__printf__, 2, 3))) static void append(
    struct text *text, const char *format, ...) {
  const size_t space = sizeof text->data - text->size;
  va_list arguments;
  int length;

  va_start(arguments, format);
  length = vsnprintf(text->data + text->size, space, format, arguments);
  va_end(arguments);
  if (length < 0 || (size_t)length >= space) {
    (void)fprintf(stderr, "the output is too long\n");
    exit(EXIT_FAILURE);
  }
  text->size += (size_t)length;
}

static void on_error(void *data, const char *message, int errnum) {
  append(data, "  error %s (%d)\n", message, errnum);
}

static void on_symbol(void *data, uintptr_t address ATTRIBUTE_UNUSED,
                      const char *name, uintptr_t value, uintptr_t size) {
  append(data, "  symbol %s 0x%" PRIxPTR " 0x%" PRIxPTR "\n",
         name == NULL ? "-" : name, value, size);
}

static int on_frame(void *data, uintptr_t pc ATTRIBUTE_UNUSED,
                    const char *filename, int line, const char *function) {
  append(data, "  frame %s:%d %s\n", filename == NULL ? "-" : filename, line,
         function == NULL ? "-" : function);
  return 0;
}

// Do the lookup that LINE of the expected output names, if it names one.
static void look_up(struct backtrace_state *state, const char *line) {
  static const char syminfo[] = "syminfo ";
  static const char pcinfo[] = "pcinfo ";

  if (strncmp(line, syminfo, sizeof syminfo - 1) == 0) {
    const uintptr_t address =
        (uintptr_t)strtoull(line + sizeof syminfo - 1, NULL, 16);

    append(&actual, "syminfo 0x%" PRIxPTR "\n", address);
    (void)backtrace_syminfo(state, address, on_symbol, on_error, &actual);
  } else if (strncmp(line, pcinfo, sizeof pcinfo - 1) == 0) {
    const uintptr_t address =
        (uintptr_t)strtoull(line + sizeof pcinfo - 1, NULL, 16);

    append(&actual, "pcinfo 0x%" PRIxPTR "\n", address);
    (void)backtrace_pcinfo(state, address, on_frame, on_error, &actual);
  }
}

// Print the first line in which ACTUAL and EXPECTED differ.
static void print_difference(const char *name) {
  size_t start = 0;

  for (size_t i = 0; actual.data[i] == expected.data[i]; ++i) {
    if (actual.data[i] == '\n') {
      start = i + 1;
    }
  }
  (void)fprintf(stderr, "%s:\n  expected: %.*s\n  actual:   %.*s\n", name,
                (int)strcspn(expected.data + start, "\n"),
                expected.data + start, (int)strcspn(actual.data + start, "\n"),
                actual.data + start);
}

static void check_file(const char *input_directory,
                       const char *expected_directory, const char *name,
                       int flags) {
  char input[LINE_SIZE];
  char path[LINE_SIZE];
  char line[LINE_SIZE];
  char test[LINE_SIZE];
  int passed = 0;
  FILE *stream;
  struct backtrace_state *state;

  (void)snprintf(input, sizeof input, "%s/%s", input_directory, name);
  (void)snprintf(path, sizeof path, "%s/%s.expected", expected_directory, name);
  stream = fopen(path, "r");
  if (stream == NULL) {
    perror(path);
    ++failures;
    return;
  }
  memset(&expected, 0, sizeof expected);
  memset(&actual, 0, sizeof actual);
  // Never the program of this test, also if INPUT does not exist.
  state = backtrace_create_state(input, flags | BACKTRACE_FLAG_FILE_ONLY,
                                 on_error, &actual);
  while (fgets(line, sizeof line, stream) != NULL) {
    if (line[0] != '#' && line[0] != '\n') {
      append(&expected, "%s", line);
      look_up(state, line);
    }
  }
  (void)fclose(stream);

  if (expected.size == 0) {
    (void)fprintf(stderr, "%s: no lookups\n", path);
  } else if (strcmp(expected.data, actual.data) != 0) {
    print_difference(name);
  } else {
    passed = 1;
  }
  (void)snprintf(test, sizeof test, "%s%s", name,
                 flags != 0 ? " (threaded)" : "");
  check_that(test, passed);
}

int main(int argc, char **argv) {
  // What is tested: backtrace_syminfo() and backtrace_pcinfo() with programs,
  //   libraries and debug files that other people built with GCC, Clang, Go,
  //   mold, dwp and Apple's and Microsoft's tools, for several processors.
  //   Each reader gets the files of its format, also some that it cannot use.
  // Success criteria: every lookup gives exactly the symbol, the frames and
  //   the errors of the file .expected, with and without threads. These files
  //   were compared with llvm-symbolizer and llvm-nm; the README.md beside
  //   them and their comments explain the differences.
  // Why it matters: the files that the other tests build in memory show what
  //   we believe compilers and linkers write; these show what they do write.
  if (argc < 4) {
    (void)fprintf(stderr, "usage: %s <files> <expected> <file>...\n", argv[0]);
    return EXIT_FAILURE;
  }
  for (int i = 3; i < argc; ++i) {
    for (int threaded = 0; threaded <= BACKTRACE_SUPPORTS_THREADS; ++threaded) {
      check_file(argv[1], argv[2], argv[i], threaded);
    }
  }
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
