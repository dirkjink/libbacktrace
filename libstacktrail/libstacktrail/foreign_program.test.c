// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// Look every address of the program testing/foreign_program/ up, which
// tools/build_foreign_program.sh has built for another system or processor.
//
// Usage: <program> <directory of the source> <list of the built programs>
//        <expected output>
//
// Each line of the list has what the lookups must find (enum contents) and the
// path of a program. <path>.symbols is the output of nm for it.

#include <libstacktrail/private/config.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
  LINE_SIZE = 1024,
  NAME_SIZE = 64,
  FUNCTIONS_MAX = 32,
  MARKS_MAX = 64,
  SYMBOLS_MAX = 256,
  FUNCTION_SIZE_MAX = 4096,
  ALIGNMENT_MAX = 64,  // Of a function; GCC 14 aligns sections to 32 or 64.
  OUTPUT_LINES_MAX = 512,
  OUTPUT_LINE_SIZE = 256,
  GENERATED_FIRST = 500,  // The number in the #line of main.c.
  GENERATED_LAST = 503
};

// What a program can tell about its addresses.
enum contents {
  CONTENTS_LINES,   // Functions, files and lines: built with -g.
  CONTENTS_NAMES,   // The names of functions: a release without -g.
  CONTENTS_NOTHING  // A release after strip.
};

// The lines of a function, from BEGIN to END in the source.
struct function {
  char name[NAME_SIZE];
  const char *file;
  int first;
  int last;
};

// A line with AT.
struct mark {
  char name[NAME_SIZE];
  int line;
};

struct symbol {
  char name[NAME_SIZE];
  char type;
  uintptr_t address;
};

struct output {
  char lines[OUTPUT_LINES_MAX][OUTPUT_LINE_SIZE];
  int count;
};

static struct function functions[FUNCTIONS_MAX];
static int functions_count;
static struct mark marks[MARKS_MAX];
static int marks_count;
static struct symbol symbols[SYMBOLS_MAX];
static int symbols_count;

// The frames that some address must have, innermost first: each a function and
// the name of a mark.
static const struct {
  const char *frames[MAX_FRAMES][2];
} chains[] = {
    {{{"plain", "plain"}}},
    {{{"same_name", "same_name_main"}}},
    {{{"same_name", "same_name_second"}}},
    {{{"middle", "middle"}, {"nested", "nested_calls_middle"}}},
    {{{"inner", "inner"},
      {"middle", "middle_calls_inner"},
      {"nested", "nested_calls_middle"}}},
    {{{"inner", "inner"}, {"twice", "twice_first"}}},
    {{{"inner", "inner"}, {"twice", "twice_second"}}},
    {{{"inner", "inner"}, {"loop", "loop_calls_inner"}}},
    {{{"inner", "inner"}, {"second_file", "second_calls_inner"}}},
    {{{"rare", "rare"}}},
    {{{"split", "split_unlikely"}}},
    {{{"split", "split_likely"}}},
    {{{"name_with_more_than_eight_characters", "long_name"}}},
    {{{"generated", "generated"}}},
    {{{"start", "start"}}},
};
enum { CHAINS_COUNT = sizeof chains / sizeof chains[0] };

static FILE *open_file(const char *path) {
  FILE *stream = fopen(path, "r");

  if (stream == NULL) {
    perror(path);
    exit(EXIT_FAILURE);
  }
  return stream;
}

static struct function *add_function(const char *name, const char *file,
                                     int first, int last) {
  struct function *function = &functions[functions_count];

  if (functions_count == FUNCTIONS_MAX) {
    (void)fprintf(stderr, "too many functions\n");
    exit(EXIT_FAILURE);
  }
  ++functions_count;
  (void)snprintf(function->name, sizeof function->name, "%s", name);
  function->file = file;
  function->first = first;
  function->last = last;
  return function;
}

static void add_mark(const char *name, int line) {
  if (marks_count == MARKS_MAX) {
    (void)fprintf(stderr, "too many marks\n");
    exit(EXIT_FAILURE);
  }
  (void)snprintf(marks[marks_count].name, sizeof marks[0].name, "%s", name);
  marks[marks_count].line = line;
  ++marks_count;
}

static void read_source(const char *directory, const char *file) {
  struct function *function = NULL;
  char path[LINE_SIZE];
  char text[LINE_SIZE];
  FILE *stream;

  (void)snprintf(path, sizeof path, "%s/%s", directory, file);
  stream = open_file(path);
  for (int line = 1; fgets(text, sizeof text, stream) != NULL; ++line) {
    const char *comment = strstr(text, "// ");
    char kind[NAME_SIZE];
    char name[NAME_SIZE];

    if (comment == NULL || sscanf(comment, "// %63s %63s", kind, name) != 2) {
      continue;
    }
    if (strcmp(kind, "BEGIN") == 0) {
      function = add_function(name, file, line + 1, 0);
    } else if (strcmp(kind, "END") == 0 && function != NULL) {
      function->last = line - 1;
    } else if (strcmp(kind, "AT") == 0) {
      add_mark(name, line);
    }
  }
  (void)fclose(stream);
}

static int line_of(const char *mark) {
  for (int i = 0; i < marks_count; ++i) {
    if (strcmp(marks[i].name, mark) == 0) {
      return marks[i].line;
    }
  }
  (void)fprintf(stderr, "no line with the mark %s\n", mark);
  exit(EXIT_FAILURE);
}

// The names in the symbol table without the underscore that macOS and 32-bit
// Windows put in front.
static void read_symbols(const char *program) {
  char path[LINE_SIZE + sizeof ".symbols"];
  char text[LINE_SIZE];
  FILE *stream;

  (void)snprintf(path, sizeof path, "%s.symbols", program);
  stream = open_file(path);
  symbols_count = 0;
  while (fgets(text, sizeof text, stream) != NULL &&
         symbols_count < SYMBOLS_MAX) {
    struct symbol *symbol = &symbols[symbols_count];
    unsigned long long address;
    char name[NAME_SIZE];

    if (sscanf(text, "%llx %c %63s", &address, &symbol->type, name) == 3) {
      (void)snprintf(symbol->name, sizeof symbol->name, "%s",
                     name[0] == '_' ? name + 1 : name);
      symbol->address = (uintptr_t)address;
      ++symbols_count;
    }
  }
  (void)fclose(stream);
}

static const char *base_name(const char *path) {
  const char *slash = strrchr(path, '/');
  return slash == NULL ? path : slash + 1;
}

// The function of a frame whose name, file and line fit to the source, or NULL.
static struct function *function_of_frame(const struct lookup *result,
                                          int index) {
  for (int i = 0; i < functions_count; ++i) {
    struct function *function = &functions[i];
    const int line = result->frames[index].line;

    // Compilers give code that they have merged the line 0, and any file; but
    // a call that is inlined has a line.
    if (strcmp(result->frames[index].function, function->name) == 0 &&
        ((line == 0 && index == 0) ||
         (strcmp(base_name(result->frames[index].file), function->file) == 0 &&
          line >= function->first && line <= function->last))) {
      return function;
    }
  }
  return NULL;
}

static int is_chain(const struct lookup *result, int chain) {
  int count = 0;

  while (count < MAX_FRAMES && chains[chain].frames[count][0] != NULL) {
    if (count >= result->calls ||
        strcmp(result->frames[count].function,
               chains[chain].frames[count][0]) != 0 ||
        result->frames[count].line != line_of(chains[chain].frames[count][1])) {
      return 0;
    }
    ++count;
  }
  return count == result->calls;
}

static void print_frames(uintptr_t address, const struct lookup *result) {
  (void)fprintf(stderr, "  0x%llx: %s\n", (unsigned long long)address,
                result->message);
  for (int i = 0; i < result->calls && i < MAX_FRAMES; ++i) {
    (void)fprintf(stderr, "    %s at %s:%d\n", result->frames[i].function,
                  result->frames[i].file, result->frames[i].line);
  }
}

// Whether SYMBOL is FUNCTION or a part of it that GCC has moved to another
// place, such as "split.cold".
static int is_part_of(const char *symbol, const char *function) {
  const size_t length = strlen(function);

  return strncmp(symbol, function, length) == 0 &&
         (symbol[length] == '\0' || symbol[length] == '.');
}

static int is_code(const struct symbol *symbol) {
  return symbol->type == 'T' || symbol->type == 't';
}

// Whether the addresses from GAP to END, of which the library does not know
// all, can be behind the end of SYMBOL. GAP is 0 if there are none.
static int is_padding(const struct symbol *symbol, uintptr_t gap, uintptr_t end,
                      uintptr_t gap_max) {
  if (gap != 0 && end - gap > gap_max) {
    (void)fprintf(stderr, "in %s: nothing known from 0x%llx to 0x%llx\n",
                  symbol->name, (unsigned long long)gap,
                  (unsigned long long)end);
    return 0;
  }
  return 1;
}

// Look the addresses from SYMBOL up to END up. The function may end up to
// GAP_MAX addresses before END. Return whether all is right.
static int check_function(struct stacktrail_state *state,
                          const struct symbol *symbol, uintptr_t end,
                          uintptr_t gap_max, uintptr_t *found_chains) {
  uintptr_t gap = 0;
  uintptr_t without_line = 0;
  uintptr_t size;
  int passed = 1;

  for (uintptr_t address = symbol->address; address < end; ++address) {
    struct lookup result;
    struct function *function = NULL;

    memset(&result, 0, sizeof result);
    (void)stacktrail_pcinfo(state, address, lookup_on_frame, lookup_on_error,
                            &result);
    if (address != symbol->address && result.errors == 0 && result.calls == 1 &&
        (result.frames[0].file[0] == '\0' ||
         result.frames[0].function[0] == '\0')) {
      // Between two functions, so up to END: see below for another frame.
      gap = gap == 0 ? address : gap;
      continue;
    }
    without_line += result.calls > 0 && result.frames[0].line == 0;
    for (int i = 0; i < result.calls && i < MAX_FRAMES; ++i) {
      function = function_of_frame(&result, i);
      if (function == NULL) {
        break;
      }
    }
    if (result.errors != 0 || function == NULL || gap != 0 ||
        !is_part_of(symbol->name, function->name)) {
      (void)fprintf(stderr, "in %s:\n", symbol->name);
      print_frames(address, &result);
      passed = 0;
      break;
    }
    for (int i = 0; i < CHAINS_COUNT; ++i) {
      if (found_chains[i] == 0 && is_chain(&result, i)) {
        found_chains[i] = address;
      }
    }
  }
  size = (gap == 0 ? end : gap) - symbol->address;
  if (passed && 2 * without_line >= size) {
    (void)fprintf(stderr, "in %s: %llu of %llu addresses have no line\n",
                  symbol->name, (unsigned long long)without_line,
                  (unsigned long long)size);
    passed = 0;
  }
  return passed && is_padding(symbol, gap, end, gap_max);
}

// The same without debug information: only the name of SYMBOL is known, or
// nothing at all.
static int check_function_without_lines(struct stacktrail_state *state,
                                        const struct symbol *symbol,
                                        uintptr_t end, uintptr_t gap_max,
                                        enum contents contents) {
  uintptr_t gap = 0;

  for (uintptr_t address = symbol->address; address < end; ++address) {
    const char *name = contents == CONTENTS_NAMES ? symbol->name : "";
    struct lookup result;
    int passed;

    memset(&result, 0, sizeof result);
    (void)stacktrail_pcinfo(state, address, lookup_on_frame, lookup_on_error,
                            &result);
    if (contents == CONTENTS_NOTHING && result.calls == 0) {
      // Without any symbol, the library says what is missing.
      passed = result.errors == 1 &&
               strncmp(result.message, "no debug info in ", 17) == 0;
    } else {
      passed = result.errors == 0 && result.calls == 1 &&
               result.frames[0].file[0] == '\0' && result.frames[0].line == 0;
      if (contents == CONTENTS_NAMES && address != symbol->address &&
          result.frames[0].function[0] == '\0') {
        // Between two functions, so up to END.
        gap = gap == 0 ? address : gap;
      } else {
        passed =
            passed && gap == 0 && strcmp(result.frames[0].function, name) == 0;
      }
    }
    if (!passed) {
      (void)fprintf(stderr, "in %s:\n", symbol->name);
      print_frames(address, &result);
      return 0;
    }
  }
  return is_padding(symbol, gap, end, gap_max);
}

// Check that nothing names SYMBOL.
static int check_no_symbol(struct stacktrail_state *state,
                           const struct symbol *symbol) {
  struct lookup result;

  memset(&result, 0, sizeof result);
  (void)stacktrail_syminfo(state, symbol->address, lookup_on_symbol,
                           lookup_on_error, &result);
  if (result.has_name) {
    (void)fprintf(stderr, "symbol %s: found \"%s\" without symbols\n",
                  symbol->name, result.name);
    return 0;
  }
  return 1;
}

static int check_symbol_name(struct stacktrail_state *state,
                             const struct symbol *symbol, int offset) {
  struct lookup result;

  memset(&result, 0, sizeof result);
  (void)stacktrail_syminfo(state, symbol->address + (uintptr_t)offset,
                           lookup_on_symbol, lookup_on_error, &result);
  if (result.errors != 0 || strcmp(result.name, symbol->name) != 0 ||
      result.value != symbol->address) {
    (void)fprintf(stderr, "symbol %s+%d: found \"%s\" %s\n", symbol->name,
                  offset, result.name, result.message);
    return 0;
  }
  return 1;
}

// Whether the source has the function of the symbol NAME.
static int is_known(const char *name) {
  for (int i = 0; i < functions_count; ++i) {
    if (is_part_of(name, functions[i].name)) {
      return 1;
    }
  }
  return 0;
}

static int check_symbols(struct stacktrail_state *state, enum contents contents,
                         uintptr_t *found_chains) {
  int functions_checked = 0;
  int passed = 1;

  for (int i = 0; i < symbols_count; ++i) {
    const struct symbol *symbol = &symbols[i];
    uintptr_t end = symbol->address + FUNCTION_SIZE_MAX;
    uintptr_t gap_max = FUNCTION_SIZE_MAX;
    // The reader of Mach-O does not report the last symbol: nothing says where
    // it ends.
    const int has_name =
        contents != CONTENTS_NOTHING &&
        (!LIBSTACKTRAIL_TEST_IS_MACHO || i + 1 < symbols_count);

    if (LIBSTACKTRAIL_TEST_FINDS_DATA && has_name &&
        strcmp(symbol->name, "shared_value") == 0) {
      passed &= check_symbol_name(state, symbol, 0);
    }
    if (!is_code(symbol) || !is_known(symbol->name)) {
      continue;
    }
    // The next symbol can be another one for the same address, such as ".text"
    // in a Windows program of GCC; the locale decides which one nm puts first.
    for (int j = i + 1; j < symbols_count; ++j) {
      if (symbols[j].address > symbol->address) {
        end = symbols[j].address < end ? symbols[j].address : end;
        break;
      }
    }
    // Something else than a function of the source, or nothing, can be far
    // away.
    for (int j = i + 1; j < symbols_count; ++j) {
      if (symbols[j].address == end && is_code(&symbols[j]) &&
          is_known(symbols[j].name)) {
        // Padding is shorter than the alignment of what follows.
        gap_max = (end & (0 - end)) - 1;
        gap_max = gap_max < ALIGNMENT_MAX ? gap_max : ALIGNMENT_MAX - 1;
      }
    }
    ++functions_checked;
    passed &= contents == CONTENTS_LINES
                  ? check_function(state, symbol, end, gap_max, found_chains)
                  : check_function_without_lines(state, symbol, end, gap_max,
                                                 contents);
    if (contents == CONTENTS_NOTHING) {
      passed &= check_no_symbol(state, symbol);
    }
    if (has_name) {
      passed &= check_symbol_name(state, symbol, 0) &&
                check_symbol_name(state, symbol, 1);
    }
  }
  return passed && functions_checked > 0;
}

// Append a line to the output, which goes to the file too.
static void put_line(struct output *output, const char *line) {
  if (output->count == OUTPUT_LINES_MAX) {
    (void)fprintf(stderr, "too many lines of output\n");
    exit(EXIT_FAILURE);
  }
  (void)snprintf(output->lines[output->count], sizeof output->lines[0], "%s",
                 line);
  ++output->count;
}

// Put the frames that the library finds for ADDRESS, innermost first. NAME is
// the function that is really there, for a program that does not tell it.
static void put_lookup(struct output *output, struct stacktrail_state *state,
                       uintptr_t address, const char *name) {
  char line[OUTPUT_LINE_SIZE];
  struct lookup result;
  int length;

  memset(&result, 0, sizeof result);
  (void)stacktrail_pcinfo(state, address, lookup_on_frame, lookup_on_error,
                          &result);
  length =
      snprintf(line, sizeof line, "0x%016llx ", (unsigned long long)address);
  if (result.calls == 0 || result.frames[0].function[0] == '\0') {
    (void)snprintf(line + length, sizeof line - (size_t)length, " ? (%s)",
                   name);
  }
  for (int i = 0;
       i < result.calls && i < MAX_FRAMES &&
       result.frames[i].function[0] != '\0' && length < (int)sizeof line;
       ++i) {
    length += snprintf(line + length, sizeof line - (size_t)length, "%s %s",
                       i == 0 ? "" : " <", result.frames[i].function);
    if (result.frames[i].file[0] != '\0' && length < (int)sizeof line) {
      length +=
          snprintf(line + length, sizeof line - (size_t)length, " %s:%d",
                   base_name(result.frames[i].file), result.frames[i].line);
    }
  }
  put_line(output, line);
}

// The address of the function INDEX of the source, or 0. Functions with the
// same name are in the order of the source.
static uintptr_t address_of(int index) {
  int skip = 0;

  for (int i = 0; i < index; ++i) {
    skip += strcmp(functions[i].name, functions[index].name) == 0;
  }
  for (int i = 0; i < symbols_count; ++i) {
    if (is_code(&symbols[i]) &&
        strcmp(symbols[i].name, functions[index].name) == 0 && skip-- == 0) {
      return symbols[i].address;
    }
  }
  return 0;
}

// Put what the library finds in PROGRAM: the first address of each chain, or
// without debug information the start of each function.
static void put_program(struct output *output, const char *program,
                        struct stacktrail_state *state, enum contents contents,
                        const uintptr_t *found_chains) {
  char line[OUTPUT_LINE_SIZE];

  (void)snprintf(line, sizeof line, "[%s]", base_name(program));
  put_line(output, line);
  if (contents == CONTENTS_LINES) {
    for (int i = 0; i < CHAINS_COUNT; ++i) {
      if (found_chains[i] != 0) {
        put_lookup(output, state, found_chains[i], "");
      }
    }
  } else {
    for (int i = 0; i < functions_count; ++i) {
      const uintptr_t address = address_of(i);
      if (address != 0) {
        put_lookup(output, state, address, functions[i].name);
      }
    }
  }
  put_line(output, "");
}

static void write_output(const struct output *output, const char *list) {
  char path[LINE_SIZE + sizeof ".actual"];
  FILE *stream;

  (void)snprintf(path, sizeof path, "%s.actual", list);
  stream = fopen(path, "w");
  if (stream == NULL) {
    perror(path);
    exit(EXIT_FAILURE);
  }
  for (int i = 0; i < output->count; ++i) {
    (void)fprintf(stream, "%s\n", output->lines[i]);
    (void)printf("%s\n", output->lines[i]);
  }
  if (fclose(stream) != 0) {
    perror(path);
    exit(EXIT_FAILURE);
  }
}

static void read_output(struct output *output, const char *path) {
  char line[OUTPUT_LINE_SIZE];
  FILE *stream = open_file(path);

  while (fgets(line, sizeof line, stream) != NULL) {
    line[strcspn(line, "\r\n")] = '\0';
    put_line(output, line);
  }
  (void)fclose(stream);
}

// LINE behind its address: compilers and linkers of other versions put the
// functions at other addresses. check_symbols compares the real ones with nm.
static const char *without_address(const char *line) {
  return strncmp(line, "0x", 2) == 0 ? line + strcspn(line, " ") : line;
}

// Compare each program of ACTUAL with the one of the same name in EXPECTED,
// which can have more: some compilers cannot build all of them.
static int check_output(const struct output *actual,
                        const struct output *expected) {
  int passed = 1;
  int j = 0;

  for (int i = 0; i < actual->count; ++i) {
    const char *line = actual->lines[i];

    if (line[0] == '[') {
      j = 0;
      while (j < expected->count && strcmp(expected->lines[j], line) != 0) {
        ++j;
      }
    }
    if (j >= expected->count || strcmp(without_address(expected->lines[j]),
                                       without_address(line)) != 0) {
      (void)fprintf(stderr, "expected: %s\nfound:    %s\n",
                    j < expected->count ? expected->lines[j] : "(nothing)",
                    line);
      passed = 0;
    }
    ++j;
  }
  return passed;
}

static void check_program(const char *program, enum contents contents,
                          int flags, struct output *output) {
  uintptr_t found_chains[CHAINS_COUNT] = {0};
  struct lookup result;
  struct stacktrail_state *state;
  int passed;

  memset(&result, 0, sizeof result);
  read_symbols(program);
  state = stacktrail_create_state(program, flags | STACKTRAIL_FLAG_FILE_ONLY,
                                  lookup_on_error, &result);
  if (state == NULL) {
    check_that(program, 0);
    return;
  }
  passed = check_symbols(state, contents, found_chains);
  for (int i = 0; contents == CONTENTS_LINES && i < CHAINS_COUNT; ++i) {
    if (found_chains[i] == 0) {
      (void)fprintf(stderr, "no address leads to %s in %s\n",
                    chains[i].frames[0][1], chains[i].frames[0][0]);
      passed = 0;
    }
  }
  if (flags == 0) {
    put_program(output, program, state, contents, found_chains);
  }
  check_that(program, passed);
}

// Split a line of the list. Return the path in it.
static const char *read_contents(const char *line, enum contents *contents) {
  static const char *const words[] = {"lines ", "names ", "nothing "};

  for (int i = 0; i < (int)(sizeof words / sizeof words[0]); ++i) {
    if (strncmp(line, words[i], strlen(words[i])) == 0) {
      *contents = (enum contents)i;
      return line + strlen(words[i]);
    }
  }
  (void)fprintf(stderr, "unknown contents: %s\n", line);
  exit(EXIT_FAILURE);
}

int main(int argc, char **argv) {
  // What is tested: programs that compilers and linkers have built for other
  //   systems and processors: the source in testing/foreign_program/ with DWARF
  //   4 and 5, with and without optimization, and in the other ways that the
  //   target has, such as compressed debug information; also a release
  //   without debug information, before and after strip. Every address of every
  //   function is looked up, and the symbols that nm names.
  // Success criteria: each frame names a function of the source and a line
  //   inside it, the outermost one the function of the symbol; every line that
  //   the source marks is found, through each chain of inlined functions; a
  //   symbol has the name and the address that nm gives. The release leads to
  //   the names of the functions, without files and lines, and after strip to
  //   no name, rather than to a wrong one. The output is the one in
  //   tests/data/foreign-program/, but for the addresses.
  // Why it matters: the library reads the files of macOS and Windows, but
  //   most development happens on Linux; the files that other tests write
  //   themselves show only what their author knows about compilers.
  char line[LINE_SIZE];
  static struct output actual;
  static struct output expected;
  int programs_count[CONTENTS_NOTHING + 1] = {0};
  FILE *stream;

  if (argc != 4) {
    (void)fprintf(stderr, "usage: %s <source directory> <list> <expected>\n",
                  argv[0]);
    return EXIT_FAILURE;
  }
  read_source(argv[1], "main.c");
  read_source(argv[1], "second.c");
  read_source(argv[1], "inlined.h");
  (void)add_function("generated", "generated.y", GENERATED_FIRST,
                     GENERATED_LAST);
  add_mark("generated", GENERATED_FIRST + 1);

  stream = open_file(argv[2]);
  while (fgets(line, sizeof line, stream) != NULL) {
    enum contents contents;
    const char *program;

    line[strcspn(line, "\n")] = '\0';
    program = read_contents(line, &contents);
    ++programs_count[contents];
    for (int threaded = 0; threaded <= STACKTRAIL_SUPPORTS_THREADS;
         ++threaded) {
      check_program(program, contents, threaded, &actual);
    }
  }
  (void)fclose(stream);
  write_output(&actual, argv[2]);
  read_output(&expected, argv[3]);
  check_that("the output is the expected one, but for the addresses",
             check_output(&actual, &expected));
  check_that("there are programs of each kind",
             programs_count[CONTENTS_LINES] > 0 &&
                 programs_count[CONTENTS_NAMES] > 0 &&
                 programs_count[CONTENTS_NOTHING] > 0);
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
