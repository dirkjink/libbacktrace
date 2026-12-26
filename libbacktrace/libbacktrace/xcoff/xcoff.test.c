// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libbacktrace/private/config.h>
#include <libbacktrace/private/internal.h>
#include <libbacktrace/private/platform_config.h>
#include <libbacktrace/testing/dwarf_unit.h>
#include <libbacktrace/testing/object_file.h>
#include <libbacktrace/testing/testlib.h>

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ldr.h>
#include <unistd.h>

// The reader is compiled for one size only; the build runs the test for both.
#define IS_64 (BACKTRACE_XCOFF_SIZE == 64)

// Where AIX loads the text section of an executable, and its offset in the
// file.
#define TEXT_BASE (IS_64 ? UINT64_C(0x100000000) : UINT64_C(0x10000000))
#define TEXT_OFFSET 0x100

// A symbol with its auxiliary entry, which has the size of the function.
static void put_symbol(struct object_file *file, uint64_t address,
                       uint32_t name, uint32_t type, uint32_t size) {
  if (IS_64) {
    object_file_put(file, address, 8);
    object_file_put(file, name, 4);
  } else {
    object_file_put(file, 0, 4);
    object_file_put(file, name, 4);
    object_file_put(file, address, 4);
  }
  object_file_put(file, 1, 2);  // section number
  object_file_put(file, type, 2);
  object_file_put(file, 2, 1);  // storage class: C_EXT
  object_file_put(file, 1, 1);  // number of auxiliary entries

  const size_t end = file->size + 18;
  object_file_pad(file, file->size + (IS_64 ? 8 : 4));
  object_file_put(file, size, 4);
  object_file_pad(file, end);
}

// An executable with the functions ".first" of 0x20 bytes at offset 0x10 of
// the text section and ".second" of 0x10 bytes at 0x40, and a variable in
// between.
static struct object_file xcoff_file(void) {
  const uint32_t function = 0x20;
  const size_t word = IS_64 ? 8 : 4;
  const size_t header_size = IS_64 ? 24 : 20;
  const size_t section_size = IS_64 ? 72 : 40;
  const size_t symbols = header_size + section_size;
  const uint64_t text = TEXT_BASE + TEXT_OFFSET;
  struct object_file file = {.size = 0};

  object_file_put(&file, IS_64 ? 0767 : 0737, 2);  // magic
  object_file_put(&file, 1, 2);                    // sections
  object_file_put(&file, 0, 4);                    // time stamp
  object_file_put(&file, symbols, word);
  if (!IS_64) {
    object_file_put(&file, 6, 4);  // number of symbols
  }
  object_file_put(&file, 0, 2);  // size of the optional header
  object_file_put(&file, 0, 2);  // flags
  if (IS_64) {
    object_file_put(&file, 6, 4);  // number of symbols
  }

  object_file_put_text(&file, ".text", 8);
  object_file_put(&file, text, word);   // physical address
  object_file_put(&file, text, word);   // virtual address
  object_file_put(&file, 0x100, word);  // size
  object_file_put(&file, TEXT_OFFSET, word);
  object_file_pad(&file, header_size + 8 + (6 * word) + (IS_64 ? 8 : 4));
  object_file_put(&file, 0x20, 4);  // flags: STYP_TEXT
  object_file_pad(&file, symbols);

  put_symbol(&file, text + 0x10, 4, function, 0x20);
  put_symbol(&file, text + 0x34, 11, 0, 4);
  put_symbol(&file, text + 0x40, 16, function, 0x10);

  object_file_put(&file, 24, 4);  // size of the string table
  object_file_put_text(&file, ".first", 7);
  object_file_put_text(&file, "data", 5);
  object_file_put_text(&file, ".second", 8);
  return file;
}

static void put_header(struct object_file *file, size_t sections,
                       size_t symbols, size_t count) {
  object_file_put(file, IS_64 ? 0767 : 0737, 2);
  object_file_put(file, sections, 2);
  object_file_put(file, 0, 4);
  object_file_put(file, symbols, IS_64 ? 8 : 4);
  if (!IS_64) {
    object_file_put(file, count, 4);
  }
  object_file_put(file, 0, 4);
  if (IS_64) {
    object_file_put(file, count, 4);
  }
}

static void put_section(struct object_file *file, const char *name,
                        uint64_t address, uint64_t size, uint64_t offset,
                        uint64_t lines, uint32_t lines_count, uint32_t flags) {
  const size_t word = IS_64 ? 8 : 4;
  const size_t end = file->size + (IS_64 ? 72 : 40);

  object_file_put_text(file, name, 8);
  object_file_put(file, address, word);
  object_file_put(file, address, word);
  object_file_put(file, size, word);
  object_file_put(file, offset, word);
  object_file_put(file, 0, word);
  object_file_put(file, lines, word);
  object_file_put(file, 0, IS_64 ? 4 : 2);
  object_file_put(file, lines_count, IS_64 ? 4 : 2);
  object_file_put(file, flags, 4);
  object_file_pad(file, end);
}

// An executable with the DWARF sections of a unit at the start of .text.
static struct object_file xcoff_debug_file(void) {
  static const struct {
    enum dwarf_section section;
    uint32_t flags;
    const char *name;
  } kinds[] = {{DEBUG_INFO, 0x10010, ".dwinfo"},
               {DEBUG_LINE, 0x20010, ".dwline"},
               {DEBUG_ABBREV, 0x60010, ".dwabrev"},
               {DEBUG_STR, 0x70010, ".dwstr"},
               {DEBUG_RANGES, 0x80010, ".dwrnges"}};
  static struct dwarf_unit_sections sections;
  const size_t count = sizeof kinds / sizeof kinds[0];
  const uint64_t text = TEXT_BASE + TEXT_OFFSET;
  struct unit_options options = plain_unit(4, text);
  struct object_file file = {.size = 0};
  struct object_file content = {.size = 0};
  size_t offsets[DEBUG_MAX];
  const size_t content_offset =
      (IS_64 ? 24U : 20U) + ((count + 1) * (IS_64 ? 72U : 40U));

  memset(&sections, 0, sizeof sections);
  set_big_endian(&sections, 1);
  options.address_size = IS_64 ? 8 : 4;
  options.string_form = FORM_STRP;
  options.ranges = RANGES_V4;
  (void)add_unit(&sections, &options);
  put_debug_sections(&content, &sections, offsets);

  put_header(&file, count + 1, 0, 0);
  put_section(&file, ".text", text, 0x100, TEXT_OFFSET, 0, 0, 0x20);
  for (size_t i = 0; i < count; ++i) {
    put_section(&file, kinds[i].name, 0, sections.data[kinds[i].section].size,
                content_offset + offsets[kinds[i].section], 0, 0,
                kinds[i].flags);
  }
  object_file_put_bytes(&file, content.data, content.size);
  return file;
}

// The same with the symbol "outer" at 0x10, as in the DWARF, and a wrong
// version of the unit if IS_DAMAGED is not 0.
static struct object_file xcoff_symbol_and_debug_file(int is_damaged) {
  // .text and the DWARF sections, of which .dwinfo has the first content.
  const size_t sections = 6;
  const size_t info = (IS_64 ? 24U : 20U) + (sections * (IS_64 ? 72U : 40U));
  struct object_file file = xcoff_debug_file();

  if (is_damaged) {
    object_file_set(&file, info + 4, 0x7777, 2);
  }
  object_file_set(&file, 8, file.size, IS_64 ? 8 : 4);
  object_file_set(&file, IS_64 ? 20 : 12, 2, 4);
  put_symbol(&file, TEXT_BASE + TEXT_OFFSET + 0x10, 4, 0x20, 0x20);
  object_file_put(&file, 11, 4);  // size of the string table
  object_file_put_text(&file, ".outer", 7);
  return file;
}

// A symbol with an auxiliary entry of which the test sets the first bytes.
static size_t put_line_symbol(struct object_file *file, uint64_t value,
                              uint32_t name, uint32_t type, uint32_t class) {
  if (IS_64) {
    object_file_put(file, value, 8);
    object_file_put(file, name, 4);
  } else {
    object_file_put(file, 0, 4);
    object_file_put(file, name, 4);
    object_file_put(file, value, 4);
  }
  object_file_put(file, 1, 2);
  object_file_put(file, type, 2);
  object_file_put(file, class, 1);
  object_file_put(file, 1, 1);
  object_file_pad(file, file->size + 18);
  return file->size - 18;
}

static void put_function(struct object_file *file, uint64_t address,
                         uint32_t name, uint64_t lines) {
  const size_t aux = put_line_symbol(file, address, name, 0x20, 2);  // C_EXT
  object_file_set(file, aux + (IS_64 ? 8 : 4), 0x20, 4);
  object_file_set(file, aux + (IS_64 ? 0 : 8), lines, IS_64 ? 8 : 4);
}

// The begin of a function (".bf") with its first line.
static void put_first_line(struct object_file *file, uint32_t name,
                           uint32_t line) {
  const size_t aux = put_line_symbol(file, 0, name, 0, 101);  // C_FCN
  if (IS_64) {
    object_file_set(file, aux, line, 4);
  } else {
    object_file_set(file, aux + 2, line >> 16, 2);
    object_file_set(file, aux + 4, line & 0xffff, 2);
  }
}

static void put_line_entry(struct object_file *file, uint64_t address,
                           uint32_t line) {
  object_file_put(file, address, IS_64 ? 8 : 4);
  object_file_put(file, line, IS_64 ? 4 : 2);
}

// What is special in the file below.
enum lines_form {
  ONE_INCLUDE,
  // The last line of "first" is from "one.h", which the symbols name behind
  // "inc.h".
  TWO_INCLUDES,
  // "second" is in "inc.h" as a whole, so that its lines are relative.
  INCLUDED_FUNCTION,
  // The number of lines is in a section of its own (32 bits only).
  OVERFLOW_SECTION,
  // The name of the source file is in the string table.
  LONG_FILE_NAME
};
static const char long_file_name[] = "a_name_with_more_than_14_bytes.c";

// An executable with the line numbers of XCOFF instead of DWARF: "first" at
// 0x10 in "main.c" starts at FIRST_LINE; "second" at 0x40 has lines from the
// include file "inc.h".
static struct object_file xcoff_lines_file(enum lines_form form,
                                           uint32_t first_line) {
  const int two_includes = form == TWO_INCLUDES;
  const size_t sections = form == OVERFLOW_SECTION ? 2 : 1;
  const size_t entry = IS_64 ? 12 : 6;
  const size_t lines =
      (IS_64 ? 24 : 20) + (sections * (size_t)(IS_64 ? 72 : 40));
  const size_t symbols = lines + (6 * entry);
  const size_t included =
      lines + ((form == INCLUDED_FUNCTION ? 3U : 4U) * entry);
  const uint64_t text = TEXT_BASE + TEXT_OFFSET;
  const size_t count = two_includes ? 9 : 7;
  struct object_file file = {.size = 0};
  size_t aux;

  put_header(&file, sections, symbols, count * 2);
  if (form == OVERFLOW_SECTION) {
    put_section(&file, ".text", text, 0x100, TEXT_OFFSET, lines, 0xffff, 0x20);
    // The addresses are the numbers, and the lines the number of the section.
    put_section(&file, ".ovrflo", 6, 0, 0, lines, 1, 0x8000);
  } else {
    put_section(&file, ".text", text, 0x100, TEXT_OFFSET, lines, 6, 0x20);
  }

  put_line_entry(&file, 0, 0);  // Points to the symbol of "first".
  put_line_entry(&file, text + 0x10, 1);
  put_line_entry(&file, text + 0x18, 3);
  put_line_entry(&file, 0, 0);  // Points to the symbol of "second".
  put_line_entry(&file, text + 0x40, 5);
  put_line_entry(&file, text + 0x48, 7);

  aux = put_line_symbol(&file, 0, 4, 0, 103);  // C_FILE
  if (form == LONG_FILE_NAME) {
    object_file_set(&file, aux + 4, 41, 4);
  } else {
    memcpy(file.data + aux, "main.c", 6);
  }
  (void)put_line_symbol(&file, included, 25, 0, 108);             // C_BINCL
  (void)put_line_symbol(&file, lines + (5 * entry), 25, 0, 109);  // C_EINCL
  if (two_includes) {
    (void)put_line_symbol(&file, lines + (2 * entry), 35, 0, 108);
    (void)put_line_symbol(&file, lines + (2 * entry), 35, 0, 109);
  }
  put_function(&file, text + 0x10, 10, lines);
  put_first_line(&file, 31, first_line);
  put_function(&file, text + 0x40, 17, lines + (3 * entry));
  put_first_line(&file, 31, 30);

  object_file_put(&file, 41 + sizeof long_file_name, 4);
  object_file_put_text(&file, ".file", 6);              // 4
  object_file_put_text(&file, ".first", 7);             // 10
  object_file_put_text(&file, ".second", 8);            // 17
  object_file_put_text(&file, "inc.h", 6);              // 25
  object_file_put_text(&file, ".bf", 4);                // 31
  object_file_put_text(&file, "one.h", 6);              // 35
  (void)object_file_put_string(&file, long_file_name);  // 41
  return file;
}

enum {
  F_SHROBJ = 0x2000,
  FLAGS_OFFSET = 18,  // In both file headers.
};

static void test_symbols(const char *path, int flags) {
  const uintptr_t text = (uintptr_t)(TEXT_BASE + TEXT_OFFSET);
  struct object_file file = xcoff_file();
  struct lookup result;

  result = object_file_syminfo(&file, path, text + 0x18);
  check_symbol("inside the first function", &result, "first", text + 0x10);
  check_that("size of the first function", result.size == 0x20);
  result = object_file_syminfo(&file, path, text + 0x40);
  check_symbol("start of the second function", &result, "second", text + 0x40);
  result = object_file_syminfo(&file, path, text + 0x34);
  check_symbol("between the functions", &result, NULL, 0);
  result = object_file_pcinfo(&file, path, text + 0x10);
  check_frame("only the symbol without debug information", &result, 0, 1, "", 0,
              "first");

  object_file_set(&file, FLAGS_OFFSET, F_SHROBJ, 2);
  result = object_file_syminfo(&file, path, text + 0x18);
  if ((flags & BACKTRACE_FLAG_FILE_ONLY) == 0) {
    check_error("shared object as program", &result, "is a shared object");
  } else {
    check_symbol("shared object as a single file", &result, "first",
                 text + 0x10);
  }
  object_file_set(&file, FLAGS_OFFSET, 0, 2);
  object_file_set(&file, 2, 0, 2);  // Number of sections.
  result = object_file_syminfo(&file, path, text);
  check_error("no text section", &result, "no text section");

  file.size = 0;
  object_file_put_text(&file, "\177ELF", 256);
  result = object_file_syminfo(&file, path, text);
  check_error("foreign file", &result, "not XCOFF");
}

// A function whose first line entry is not at its start.
static void test_late_first_entry(const char *path) {
  const uintptr_t text = (uintptr_t)(TEXT_BASE + TEXT_OFFSET);
  const size_t second_entry =
      (IS_64 ? 24 : 20) + (IS_64 ? 72 : 40) + (IS_64 ? 12 : 6);
  struct object_file file = xcoff_lines_file(ONE_INCLUDE, 10);
  struct lookup result;

  object_file_set(&file, second_entry, text + 0x14, IS_64 ? 8 : 4);
  result = object_file_pcinfo(&file, path, text + 0x12);
  check_frame("before the first line entry", &result, 0, 1, "main.c", 10,
              "first");
  file = xcoff_lines_file(ONE_INCLUDE, 0);
  object_file_set(&file, second_entry, text + 0x14, IS_64 ? 8 : 4);
  result = object_file_pcinfo(&file, path, text + 0x12);
  check_frame("no line is known", &result, 0, 1, "main.c", 0, "first");
}

// The largest negative number as first line of a function.
static void test_damaged_first_line(const char *path) {
  const uintptr_t text = (uintptr_t)(TEXT_BASE + TEXT_OFFSET);
  const struct object_file file =
      xcoff_lines_file(ONE_INCLUDE, UINT32_C(0x80000000));
  const struct lookup result = object_file_pcinfo(&file, path, text + 0x14);

  check_that("damaged first line",
             result.calls == 1 && result.errors == 0 &&
                 strcmp(result.frames[0].file, "main.c") == 0);
}

static void test_lines(const char *path) {
  const uintptr_t text = (uintptr_t)(TEXT_BASE + TEXT_OFFSET);
  struct object_file file = xcoff_debug_file();
  struct lookup result;

  result = object_file_pcinfo(&file, path, text + 4);
  check_plain_line("line", &result);
  result = object_file_pcinfo(&file, path, text + 0x24);
  check_inlined_line("inlined line", &result);
  result = object_file_syminfo(&file, path, text);
  check_error("no symbol table", &result, "no symbol table in XCOFF");

  file = xcoff_lines_file(ONE_INCLUDE, 10);
  result = object_file_pcinfo(&file, path, text + 0x14);
  check_frame("first line", &result, 0, 1, "main.c", 10, "first");
  result = object_file_pcinfo(&file, path, text + 0x1c);
  check_frame("line inside", &result, 0, 1, "main.c", 12, "first");
  result = object_file_pcinfo(&file, path, text + 0x18);
  check_frame("first address of a line", &result, 0, 1, "main.c", 12, "first");
  result = object_file_pcinfo(&file, path, text + 0x17);
  check_frame("last address of a line", &result, 0, 1, "main.c", 10, "first");
  result = object_file_pcinfo(&file, path, text + 0x2f);
  check_frame("last address of a function", &result, 0, 1, "main.c", 12,
              "first");
  result = object_file_pcinfo(&file, path, text + 0x4c);
  check_frame("line of an include file", &result, 0, 1, "inc.h", 7, "second");
  result = object_file_pcinfo(&file, path, text + 0x80);
  check_frame("behind the functions", &result, 0, 1, "", 0, "");

  file = xcoff_lines_file(TWO_INCLUDES, 10);
  result = object_file_pcinfo(&file, path, text + 0x14);
  check_frame("before the include file", &result, 0, 1, "main.c", 10, "first");
  result = object_file_pcinfo(&file, path, text + 0x1c);
  check_frame("line of the second include file", &result, 0, 1, "one.h", 3,
              "first");
  result = object_file_pcinfo(&file, path, text + 0x4c);
  check_frame("line of the first include file", &result, 0, 1, "inc.h", 7,
              "second");

  file = xcoff_lines_file(INCLUDED_FUNCTION, 10);
  result = object_file_pcinfo(&file, path, text + 0x4c);
  check_frame("function in an include file", &result, 0, 1, "inc.h", 36,
              "second");
  file = xcoff_lines_file(LONG_FILE_NAME, 10);
  result = object_file_pcinfo(&file, path, text + 0x1c);
  check_frame("long name of a file", &result, 0, 1, long_file_name, 12,
              "first");
#if BACKTRACE_XCOFF_SIZE == 32
  file = xcoff_lines_file(OVERFLOW_SECTION, 10);
  result = object_file_pcinfo(&file, path, text + 0x1c);
  check_frame("number of lines in another section", &result, 0, 1, "main.c", 12,
              "first");
#endif
}

static void check_damaged_dwarf(const char *test, const struct lookup *result,
                                uintptr_t value) {
  check_that(test, result->errors == 1 &&
                       strstr(result->message, "DWARF version") != NULL &&
                       result->calls == 1 &&
                       strcmp(result->name, "outer") == 0 &&
                       result->value == value);
}

// DWARF that cannot be used does not hide the symbols.
static void test_symbols_with_damaged_dwarf(const char *path) {
  const uintptr_t text = (uintptr_t)(TEXT_BASE + TEXT_OFFSET);
  struct object_file file = xcoff_symbol_and_debug_file(0);
  struct lookup result;

  result = object_file_syminfo(&file, path, text + 0x18);
  check_symbol("symbol next to DWARF", &result, "outer", text + 0x10);
  file = xcoff_symbol_and_debug_file(1);
  result = object_file_syminfo(&file, path, text + 0x18);
  check_damaged_dwarf("symbol next to damaged DWARF", &result, text + 0x10);
}

// Programs and shared objects whose text is not at the usual address of AIX,
// as single files: their addresses count.
static void test_other_address(const char *path) {
  const size_t word = IS_64 ? 8 : 4;
  const size_t section = IS_64 ? 24 : 20;
  // The functions of the files below stay at their addresses. With another
  // offset in the file, a loaded program would have others.
  const uintptr_t text = (uintptr_t)(TEXT_BASE + TEXT_OFFSET);
  struct object_file files[] = {xcoff_file(), xcoff_lines_file(ONE_INCLUDE, 10),
                                xcoff_debug_file()};

  object_file_set_flags(BACKTRACE_FLAG_FILE_ONLY);
  for (int is_shared = 0; is_shared <= 1; ++is_shared) {
    struct lookup result;

    for (size_t i = 0; i < sizeof files / sizeof files[0]; ++i) {
      object_file_set(&files[i], FLAGS_OFFSET, is_shared ? F_SHROBJ : 0, 2);
      object_file_set(&files[i], section + 8 + (3 * word), TEXT_OFFSET + 0x1000,
                      word);
    }
    result = object_file_syminfo(&files[0], path, text + 0x18);
    check_symbol("symbol at another address", &result, "first", text + 0x10);
    result = object_file_pcinfo(&files[1], path, text + 0x1c);
    check_frame("line at another address", &result, 0, 1, "main.c", 12,
                "first");
    result = object_file_pcinfo(&files[2], path, text + 4);
    check_plain_line("line of DWARF at another address", &result);
  }
  object_file_set_flags(0);
}

// Add FILE to MODULES_STATE, as the reader does on AIX for each module that is
// loaded.
static void add_module(struct backtrace_state *modules_state,
                       const struct object_file *file, const char *path,
                       struct lookup *result) {
  fileline fileline_fn = NULL;
  int descriptor;

  object_file_write(file, path);
  descriptor = backtrace_open(path, lookup_on_error, result, NULL);
  check_that("add a module",
             descriptor >= 0 &&
                 backtrace_initialize(modules_state, path, descriptor,
                                      lookup_on_error, result, &fileline_fn));
  modules_state->fileline_fn = fileline_fn;
  object_file_remove(path);
}

// One module with the line numbers of XCOFF, and one with DWARF that is
// 0x1000 bytes behind it.
static void test_modules(const char *path) {
  const uintptr_t text = (uintptr_t)(TEXT_BASE + TEXT_OFFSET);
  const struct object_file lines = xcoff_lines_file(ONE_INCLUDE, 10);
  struct object_file dwarf = xcoff_debug_file();
  struct backtrace_state *modules_state;
  struct lookup result;
  const size_t section_offset =
      (IS_64 ? 24 : 20) + 8 + (3 * (size_t)(IS_64 ? 8 : 4));

  object_file_set(&dwarf, section_offset, TEXT_OFFSET + 0x1000, IS_64 ? 8 : 4);
  memset(&result, 0, sizeof result);
  modules_state = backtrace_create_state(path, 0, lookup_on_error, &result);
  if (modules_state == NULL) {
    check_that("create a state", 0);
    return;
  }
  add_module(modules_state, &lines, path, &result);
  add_module(modules_state, &dwarf, path, &result);
  (void)backtrace_pcinfo(modules_state, text + 0x14, lookup_on_frame,
                         lookup_on_error, &result);
  check_frame("module with XCOFF lines", &result, 0, 1, "main.c", 10, "first");
  result.calls = 0;
  (void)backtrace_pcinfo(modules_state, text + 0x1004, lookup_on_frame,
                         lookup_on_error, &result);
  check_plain_line("module with DWARF", &result);
  result.calls = 0;
  (void)backtrace_pcinfo(modules_state, text + 0x2000, lookup_on_frame,
                         lookup_on_error, &result);
  check_frame("in neither module", &result, 0, 1, "", 0, "");
}

enum { MODULE_START = 0x7000000 };

// The loaded modules: ld_info structures one after the other.
static union {
  struct ld_info first;
  char bytes[16384];  // For names of any usual length.
} loaded;
static size_t loaded_size;

// The library is built with this name instead of loadquery().
extern int libbacktrace_test_loadquery(int flags, void *buffer,
                                       unsigned int length);
int libbacktrace_test_loadquery(int flags ATTRIBUTE_UNUSED, void *buffer,
                                unsigned int length) {
  // Small buffers are refused, as with many modules.
  if (loaded_size != 0 && length < sizeof loaded.bytes) {
    errno = ENOMEM;
    return -1;
  }
  memset(buffer, 0, length);
  memcpy(buffer, &loaded, loaded_size);
  return 0;
}

// Add the module FILE at START to the list, or MEMBER of the archive FILE.
static void load_module(const char *file, const char *member, uintptr_t start) {
  static size_t last;
  const size_t names = offsetof(struct ld_info, ldinfo_filename);
  struct ld_info info;
  const size_t at = loaded_size;

  if (at != 0) {
    const unsigned int next = (unsigned int)(at - last);
    memcpy(loaded.bytes + last + offsetof(struct ld_info, ldinfo_next), &next,
           sizeof next);
  }
  if (sizeof loaded.bytes - at <
      names + strlen(file) + 1 + strlen(member) + 1 + 15) {
    (void)fprintf(stderr, "the paths of the modules are too long: %s\n", file);
    exit(EXIT_FAILURE);
  }
  memset(&info, 0, sizeof info);
  info.ldinfo_textorg = (void *)start;
  memcpy(loaded.bytes + at, &info, names);
  loaded_size += names;
  memcpy(loaded.bytes + loaded_size, file, strlen(file) + 1);
  loaded_size += strlen(file) + 1;
  memcpy(loaded.bytes + loaded_size, member, strlen(member) + 1);
  loaded_size += strlen(member) + 1;
  loaded_size = (loaded_size + 15) & ~(size_t)15;
  last = at;
}

static void put_decimal(struct object_file *file, size_t value, size_t width) {
  char text[32];

  (void)snprintf(text, sizeof text, "%-*zu", (int)width, value);
  object_file_put_bytes(file, text, width);
}

// For NEXT below: the next member follows. No member is at this offset.
enum { NEXT_FOLLOWS = 1 };

// Append the member NAME with CONTENT, which refers to the member at NEXT.
static void put_member(struct object_file *file, const char *name,
                       const struct object_file *content, size_t next) {
  const size_t length = strlen(name);
  const size_t start = (file->size + 112 + length + 3) & ~(size_t)1;
  const size_t end = (start + content->size + 1) & ~(size_t)1;

  put_decimal(file, content->size, 20);
  put_decimal(file, next == NEXT_FOLLOWS ? end : next, 20);
  for (int j = 0; j < 17; ++j) {
    put_decimal(file, 0, 4);
  }
  put_decimal(file, length, 4);
  object_file_put_bytes(file, name, length);
  object_file_pad(file, start);
  object_file_put_bytes(file, content->data, content->size);
  object_file_pad(file, end);
}

// A big archive with CONTENT twice: as "other.o" and as "shr.o". The last
// member refers to NEXT.
static struct object_file archive_file(const struct object_file *content,
                                       size_t next) {
  struct object_file file = {.size = 0};

  object_file_put_text(&file, "<bigaf>\n", 8);
  object_file_pad(&file, 68);
  put_decimal(&file, 128, 20);
  object_file_pad(&file, 128);
  put_member(&file, "other.o", content, NEXT_FOLLOWS);
  put_member(&file, "shr.o", content, next);
  return file;
}

// The absolute name of PATH<suffix>: only names that start with a slash count.
static void absolute_path(char *absolute, size_t size, const char *path,
                          const char *suffix) {
  char buffer[2048];
  char *directory = buffer;

  if (getcwd(buffer, sizeof buffer) == NULL) {
    perror("getcwd");
    exit(EXIT_FAILURE);
  }
  if (LIBBACKTRACE_IS(DOS_PATHS)) {
    // The drive is the current one.
    directory += buffer[1] == ':' ? 2 : 0;
    for (char *p = directory; *p != '\0'; ++p) {
      if (*p == '\\') {
        *p = '/';
      }
    }
  }
  (void)snprintf(absolute, size, "%s/%s%s", directory, path, suffix);
}

// A program with symbols, a shared object and a member of an archive.
static void test_loaded_modules(const char *path) {
  const uintptr_t second_start = MODULE_START + 0x10000;
  const struct object_file program = xcoff_file();
  struct object_file module = xcoff_debug_file();
  struct object_file archive;
  struct lookup result;
  char module_path[4200];
  char archive_path[4200];

  absolute_path(module_path, sizeof module_path, path, ".so");
  absolute_path(archive_path, sizeof archive_path, path, ".a");
  object_file_set(&module, FLAGS_OFFSET, F_SHROBJ, 2);
  archive = archive_file(&module, 0);
  object_file_write(&module, module_path);
  object_file_write(&archive, archive_path);
  load_module("relative", "", 1);
  load_module(module_path, "", MODULE_START);
  load_module(archive_path, "shr.o", second_start);

  result = object_file_pcinfo(&program, path, MODULE_START + TEXT_OFFSET + 4);
  check_plain_line("shared object", &result);
  result = object_file_pcinfo(&program, path, second_start + TEXT_OFFSET + 4);
  check_plain_line("member of an archive", &result);
#ifdef LIBBACKTRACE_TEST_FAILING_ALLOC
  object_file_fail_allocations(&program, path,
                               MODULE_START + TEXT_OFFSET + 0x24, 0);
  object_file_fail_allocations(&program, path,
                               second_start + TEXT_OFFSET + 0x24, 0);
  object_file_damage_other(&module, module_path, &program, path,
                           MODULE_START + TEXT_OFFSET + 0x24);
  object_file_damage_other(&archive, archive_path, &program, path,
                           second_start + TEXT_OFFSET + 0x24);
#endif
  result = object_file_syminfo(&program, path,
                               (uintptr_t)(TEXT_BASE + TEXT_OFFSET + 0x18));
  check_symbol("symbol of the program", &result, "first",
               (uintptr_t)(TEXT_BASE + TEXT_OFFSET + 0x10));

  object_file_set_flags(BACKTRACE_FLAG_FILE_ONLY);
  result = object_file_pcinfo(&program, path, MODULE_START + TEXT_OFFSET + 4);
  check_that("no shared object with a single file",
             result.calls == 1 && result.frames[0].file[0] == '\0');
  object_file_set_flags(0);

  // A chain of members that goes round, without the one that is loaded.
  archive = archive_file(&module, 128);
  object_file_write(&archive, archive_path);
  load_module(archive_path, "missing.o", second_start);
  result = object_file_pcinfo(&program, path, MODULE_START + TEXT_OFFSET + 4);
  check_plain_line("archive without an end", &result);
  loaded_size = 0;
  object_file_remove(module_path);
  object_file_remove(archive_path);
}

#if BACKTRACE_XCOFF_SIZE == 64

// The debug sections of a member are at the end of all offsets, so that the
// offset of the member is too much.
static void test_far_member(const char *path) {
  const struct object_file program = xcoff_file();
  struct object_file module = xcoff_debug_file();
  struct object_file archive;
  struct lookup result;
  char archive_path[4200];

  absolute_path(archive_path, sizeof archive_path, path, ".a");
  object_file_set(&module, FLAGS_OFFSET, F_SHROBJ, 2);
  for (size_t i = 1; i <= 5; ++i) {
    const size_t header = 24 + (i * 72);
    object_file_set(&module, header + 24, 8, 8);
    object_file_set(&module, header + 32, INT64_MAX - 0xf, 8);
  }
  archive = archive_file(&module, 0);
  object_file_write(&archive, archive_path);
  load_module(archive_path, "shr.o", MODULE_START);
  result = object_file_pcinfo(&program, path, MODULE_START + TEXT_OFFSET + 4);
  check_that("sections of a member behind the last offset",
             result.errors == 1 &&
                 strcmp(result.message, "XCOFF section out of range") == 0 &&
                 result.calls == 1 && result.frames[0].file[0] == '\0');
  loaded_size = 0;
  object_file_remove(archive_path);
}

#endif  // BACKTRACE_XCOFF_SIZE == 64

// Archives with one wrong field, and one that is missing.
static void test_damaged_archives(const char *path) {
  enum { FIRST_OFFSET = 68, HEADER = 128, NEXT = 20, NAME_LENGTH = 108 };
  static const struct {
    const char *test;
    size_t offset;
    const char *text;
    int errors;
  } cases[] = {{"no archive", 0, "<other>\n", 0},
               {"offset of the first member", FIRST_OFFSET, "x", 0},
               {"first member behind the end", FIRST_OFFSET, "99999999", 1},
               {"length of a name", HEADER + NAME_LENGTH, "x", 0},
               {"offset of the next member", HEADER + NEXT, "x", 0}};
  const struct object_file program = xcoff_file();
  const uintptr_t text = (uintptr_t)(TEXT_BASE + TEXT_OFFSET);
  struct object_file module = xcoff_debug_file();
  struct lookup result;
  char archive_path[4200];

  absolute_path(archive_path, sizeof archive_path, path, ".a");
  object_file_set(&module, FLAGS_OFFSET, F_SHROBJ, 2);
  load_module(archive_path, "shr.o", MODULE_START);
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
    struct object_file archive = archive_file(&module, 0);

    memcpy(archive.data + cases[i].offset, cases[i].text,
           strlen(cases[i].text));
    object_file_write(&archive, archive_path);
    result = object_file_syminfo(&program, path, text + 0x18);
    check_that(cases[i].test, result.errors == cases[i].errors &&
                                  strcmp(result.name, "first") == 0);
    result = object_file_pcinfo(&program, path, MODULE_START + TEXT_OFFSET + 4);
    check_that(cases[i].test, result.errors == cases[i].errors &&
                                  result.calls == 1 &&
                                  result.frames[0].file[0] == '\0' &&
                                  result.frames[0].function[0] == '\0');
  }
  object_file_remove(archive_path);
  result = object_file_syminfo(&program, path, text + 0x18);
  check_symbol("missing archive", &result, "first", text + 0x10);
  loaded_size = 0;
}

// A member with symbols and damaged DWARF, and one with the same name that is
// not for this size: the second one does not hide the symbols of the first.
static void test_members_with_one_name(const char *path) {
  const uintptr_t text = MODULE_START + TEXT_OFFSET;
  const struct object_file program = xcoff_debug_file();
  const struct object_file foreign = {.size = 128};
  struct object_file module = xcoff_symbol_and_debug_file(1);
  struct object_file archive;
  struct lookup result;
  char archive_path[4200];

  absolute_path(archive_path, sizeof archive_path, path, ".a");
  object_file_set(&module, FLAGS_OFFSET, F_SHROBJ, 2);
  archive = archive_file(&module, NEXT_FOLLOWS);
  put_member(&archive, "shr.o", &foreign, 0);
  object_file_write(&archive, archive_path);
  load_module(archive_path, "shr.o", MODULE_START);
  result = object_file_syminfo(&program, path, text + 0x18);
  check_damaged_dwarf("two members with one name", &result, text + 0x10);
  loaded_size = 0;
  object_file_remove(archive_path);
}

#ifdef LIBBACKTRACE_TEST_FAILING_ALLOC

static void test_damage(const char *path) {
  const uintptr_t text = (uintptr_t)(TEXT_BASE + TEXT_OFFSET);
  const struct object_file files[] = {xcoff_file(), xcoff_debug_file(),
                                      xcoff_lines_file(TWO_INCLUDES, 10),
                                      xcoff_symbol_and_debug_file(0)};

  for (size_t i = 0; i < sizeof files / sizeof files[0]; ++i) {
    // The second one has no symbols.
    object_file_fail_allocations(&files[i], path, text + 0x18, i != 1);
    object_file_damage(&files[i], path, text + 0x18);
  }
}

#endif  // defined(LIBBACKTRACE_TEST_FAILING_ALLOC)

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: the reader of XCOFF files on small executables that the
  //   test writes: symbols, DWARF sections, the line numbers of XCOFF, and a
  //   file in another format; and two modules, one with DWARF, one with the
  //   line numbers of XCOFF; and loaded modules, also in an archive, that a
  //   replacement of loadquery() names, and archives with a wrong field. The
  //   variants "alloc" cut the files off or change them at each byte, and make
  //   each allocation fail in turn. Single files are also shared objects, and
  //   have their text at an unusual address.
  // Success criteria: an address inside a function gives its name without
  //   the period of the file, its start and size, or its file and line; an
  //   address behind its end and a variable give no name; what is missing
  //   gives one error that says so; damaged DWARF does not hide the symbols
  //   next to it; a damaged file ends without a crash, and
  //   a damaged archive ends at all.
  // Why it matters: it shows on every system that the directory xcoff/
  //   works; no CI job runs AIX.
  char path[1024];

  object_file_path(path, sizeof path, argv[0]);
  for (int flags = 0; flags <= FILE_FLAGS_MAX; ++flags) {
    object_file_set_flags(flags);
    test_symbols(path, flags);
    test_lines(path);
    test_damaged_first_line(path);
    test_symbols_with_damaged_dwarf(path);
    test_late_first_entry(path);
  }
  object_file_set_flags(0);
  test_other_address(path);
  test_modules(path);
  test_loaded_modules(path);
  test_damaged_archives(path);
  test_members_with_one_name(path);
#if BACKTRACE_XCOFF_SIZE == 64
  test_far_member(path);
#endif
#ifdef LIBBACKTRACE_TEST_FAILING_ALLOC
  test_damage(path);
#endif
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
