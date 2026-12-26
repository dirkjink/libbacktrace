// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/testing/dwarf_unit.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef HAVE_WINDOWS_H

// Without the flag for a single file, the library reads the files that Windows
// has loaded, and not the given one.
enum { FILE_FLAGS_MIN = STACKTRAIL_FLAG_FILE_ONLY };

// The running program, at the address where it is loaded.
static void test_running_program(const char *argv0,
                                 int (*program)(int, char **)) {
  const uintptr_t address = (uintptr_t)program;
  struct lookup result;

  object_file_set_flags(0);
  result = path_syminfo(argv0, address);
  check_symbol("main", &result, "main", address);
}

#else  // !defined(HAVE_WINDOWS_H)

enum { FILE_FLAGS_MIN = 0 };

#endif  // !defined(HAVE_WINDOWS_H)

enum {
  IMAGE_BASE = 0x400000,
  SECTION = 0x1000,

  // Positions in the files. The DOS header is longer than needed.
  PE_SIGNATURE = 0x80,
  COFF_HEADER = PE_SIGNATURE + 4,
  COFF_SYMBOLS = COFF_HEADER + 8,
  COFF_SYMBOL_COUNT = COFF_HEADER + 12,
  OPTIONAL_HEADER = COFF_HEADER + 20,
  OPTIONAL_SIZE_32 = 224,
  OPTIONAL_SIZE_64 = 240,
  // The section headers of a file with PE32+.
  SECTION_HEADERS_64 = OPTIONAL_HEADER + OPTIONAL_SIZE_64,
  SECTION_HEADER_SIZE = 40,

  // Offsets in a section header.
  VIRTUAL_SIZE = 8,
  RAW_SIZE = 16,
  RAW_OFFSET = 20,
};

static void put_symbol(struct object_file *file, uint32_t value,
                       uint32_t type) {
  object_file_put(file, value, 4);
  object_file_put(file, 1, 2);  // section number
  object_file_put(file, type, 2);
  object_file_put(file, 2, 1);  // storage class: external
  object_file_put(file, 0, 1);  // number of auxiliary symbols
}

// An executable with the functions "_first" at offset 0x10 of its section,
// the name in the symbol, and "second_function" at 0x40, the name in the
// string table, and a variable in between.
static struct object_file pe_file(int is_64) {
  const uint32_t function = 0x20;
  const uint32_t optional_size = is_64 ? OPTIONAL_SIZE_64 : OPTIONAL_SIZE_32;
  const uint32_t symbols =
      OPTIONAL_HEADER + optional_size + SECTION_HEADER_SIZE;
  struct object_file file = {.size = 0};

  object_file_put_text(&file, "MZ", 0x3c);
  object_file_put(&file, PE_SIGNATURE, 4);
  object_file_pad(&file, PE_SIGNATURE);
  object_file_put_text(&file, "PE", 4);

  object_file_put(&file, is_64 ? 0x8664 : 0x14c, 2);  // machine
  object_file_put(&file, 1, 2);                       // sections
  object_file_put(&file, 0, 4);                       // time stamp
  object_file_put(&file, symbols, 4);
  object_file_put(&file, 3, 4);  // number of symbols
  object_file_put(&file, optional_size, 2);
  object_file_put(&file, 0, 2);  // characteristics

  object_file_put(&file, is_64 ? 0x20b : 0x10b, 2);  // magic: PE32+ or PE32
  object_file_pad(&file, OPTIONAL_HEADER + (is_64 ? 24 : 28));
  object_file_put(&file, IMAGE_BASE, is_64 ? 8 : 4);
  object_file_pad(&file, OPTIONAL_HEADER + optional_size);

  object_file_put_text(&file, ".text", 8);
  object_file_put(&file, 0x100, 4);  // virtual size
  object_file_put(&file, SECTION, 4);
  object_file_pad(&file, symbols);

  object_file_put_text(&file, "_first", 8);
  put_symbol(&file, 0x10, function);
  object_file_put_text(&file, "data", 8);
  put_symbol(&file, 0x20, 0);
  object_file_put(&file, 0, 4);
  object_file_put(&file, 4, 4);  // offset in the string table
  put_symbol(&file, 0x40, function);

  object_file_put(&file, 20, 4);  // size of the string table
  object_file_put_text(&file, "second_function", 16);
  return file;
}

// An executable with the DWARF sections of a unit at the start of .text,
// their names in the string table, and without symbols.
static struct object_file pe_debug_file(int is_64) {
  static const char *const names[DEBUG_MAX] = {
      ".debug_info",        ".debug_line",     ".debug_abbrev",
      ".debug_ranges",      ".debug_str",      ".debug_addr",
      ".debug_str_offsets", ".debug_line_str", ".debug_rnglists"};
  static struct dwarf_unit_sections sections;
  const uint32_t optional_size = is_64 ? OPTIONAL_SIZE_64 : OPTIONAL_SIZE_32;
  const uint32_t headers = OPTIONAL_HEADER + optional_size;
  struct unit_options options = plain_unit(5, IMAGE_BASE + SECTION);
  struct object_file file = {.size = 0};
  size_t offsets[DEBUG_MAX];
  size_t strings;

  memset(&sections, 0, sizeof sections);
  options.string_form = FORM_STRX1;
  options.ranges = RANGE_START_LENGTH;
  (void)add_unit(&sections, &options);

  object_file_put_text(&file, "MZ", 0x3c);
  object_file_put(&file, PE_SIGNATURE, 4);
  object_file_pad(&file, PE_SIGNATURE);
  object_file_put_text(&file, "PE", 4);
  object_file_put(&file, is_64 ? 0x8664 : 0x14c, 2);
  object_file_put(&file, DEBUG_MAX, 2);
  object_file_pad(&file, file.size + 12);  // No symbols yet.
  object_file_put(&file, optional_size, 2);
  object_file_put(&file, 0, 2);
  object_file_put(&file, is_64 ? 0x20b : 0x10b, 2);
  object_file_pad(&file, OPTIONAL_HEADER + (is_64 ? 24 : 28));
  object_file_put(&file, IMAGE_BASE, is_64 ? 8 : 4);
  object_file_pad(&file, headers + ((size_t)DEBUG_MAX * SECTION_HEADER_SIZE));
  put_debug_sections(&file, &sections, offsets);

  strings = file.size;
  object_file_set(&file, COFF_SYMBOLS, strings, 4);
  object_file_put(&file, 0, 4);
  for (size_t i = 0; i < (size_t)DEBUG_MAX; ++i) {
    const size_t at = headers + (i * SECTION_HEADER_SIZE);
    const size_t name = object_file_put_string(&file, names[i]) - strings;
    (void)snprintf((char *)file.data + at, 8, "/%u", (unsigned)name);
    object_file_set(&file, at + VIRTUAL_SIZE, sections.data[i].size, 4);
    object_file_set(&file, at + RAW_SIZE, sections.data[i].size, 4);
    object_file_set(&file, at + RAW_OFFSET, offsets[i], 4);
  }
  object_file_set(&file, strings, file.size - strings, 4);
  return file;
}

static void test_files(const char *path) {
  const uintptr_t start = IMAGE_BASE + SECTION;
  struct object_file file;
  struct lookup result;

  for (int is_64 = 0; is_64 <= 1; ++is_64) {
    file = pe_file(is_64);
    result = object_file_syminfo(&file, path, start + 0x28);
    check_symbol("inside the first function", &result,
                 is_64 ? "_first" : "first", start + 0x10);
    result = object_file_syminfo(&file, path, start + 0x40);
    check_symbol("start of the second function", &result, "second_function",
                 start + 0x40);
    result = object_file_syminfo(&file, path, start);
    check_symbol("before the first function", &result, NULL, 0);
    result = object_file_syminfo(&file, path, start + 0xff);
    check_symbol("end of the image", &result, "second_function", start + 0x40);
    result = object_file_syminfo(&file, path, start + 0x100);
    check_symbol("behind the image", &result, NULL, 0);
    result = object_file_pcinfo(&file, path, start + 0x10);
    check_frame("only the symbol without debug information", &result, 0, 1, "",
                0, is_64 ? "_first" : "first");

    file = pe_debug_file(is_64);
    result = object_file_pcinfo(&file, path, start + 4);
    check_plain_line("line", &result);
    result = object_file_pcinfo(&file, path, start + 0x24);
    check_inlined_line("inlined line", &result);
    result = object_file_syminfo(&file, path, start);
    check_error("no symbol table", &result, "no symbol table in PE/COFF");
    object_file_set(&file, OPTIONAL_HEADER, 0, 2);
    result = object_file_syminfo(&file, path, start);
    check_error("optional header", &result, "bad magic");
  }
}

#ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC

static void test_damage(const char *path) {
  for (int is_64 = 0; is_64 <= 1; ++is_64) {
    const struct object_file symbols = pe_file(is_64);
    const struct object_file debug = pe_debug_file(is_64);
    const uintptr_t start = IMAGE_BASE + SECTION;

    object_file_fail_allocations(&symbols, path, start + 0x10, 1);
    object_file_fail_allocations(&debug, path, start + 0x24, 0);
    object_file_damage(&symbols, path, start + 0x10);
    object_file_damage(&debug, path, start + 0x24);
  }
}

// Section names in the string table, but neither symbols nor DWARF: the state
// has nothing to keep.
static void test_unused_string_table(const char *path) {
  struct object_file file = pe_debug_file(1);

  for (size_t i = 0; i < (size_t)DEBUG_MAX; ++i) {
    object_file_set(
        &file, SECTION_HEADERS_64 + (i * SECTION_HEADER_SIZE) + VIRTUAL_SIZE, 0,
        4);
  }
  check_that("nothing is kept of a file without symbols and DWARF",
             object_file_kept_blocks(&file, path, IMAGE_BASE + SECTION) == 1);
}

#endif  // defined(LIBSTACKTRAIL_TEST_FAILING_ALLOC)

// The name of a DWARF section, cut off after the 8 bytes of a section header.
static void test_similar_section_name(const char *path) {
  struct object_file file = pe_debug_file(1);
  struct lookup result;

  memcpy(file.data + SECTION_HEADERS_64, ".debug_i", 8);
  result = object_file_pcinfo(&file, path, IMAGE_BASE + SECTION + 4);
  check_frame("section with a similar name", &result, 0, 1, "", 0, "");
}

// The string table is at the end of a page and of the file, and the name of a
// section is behind it. A view of the table can have the size of a page, but
// starts in the middle of one: what follows is nothing or another view of the
// file, where the name of a DWARF section is at the same place.
static void test_section_name_out_of_range(const char *path) {
  const struct object_file file = pe_file(1);
  const size_t section = SECTION_HEADERS_64;
  const size_t symbols = section + SECTION_HEADER_SIZE;
  const size_t page = 0x1000;
  const size_t place = 0x300;
  const size_t strings = 20;
  struct object_file changed = file;
  struct lookup result;
  char name[16] = "";

  changed.size = symbols;
  object_file_pad(&changed, place);
  (void)object_file_put_string(&changed, ".debug_info");
  object_file_pad(&changed, page - (file.size - symbols));
  object_file_set(&changed, COFF_SYMBOLS, changed.size, 4);
  object_file_put_bytes(&changed, file.data + symbols, file.size - symbols);
  (void)snprintf(name, sizeof name, "/%u", (unsigned)(strings + place));
  memcpy(changed.data + section, name, 8);
  // At the start of the file, where no DWARF section can be.
  object_file_set(&changed, section + RAW_SIZE, 0x10, 4);
  result = object_file_syminfo(&changed, path, IMAGE_BASE + SECTION + 0x40);
  check_symbol("section name behind the string table", &result,
               "second_function", IMAGE_BASE + SECTION + 0x40);
}

// The file of pe_debug_file() with the function "_first" at 0x10, and with
// DWARF in a version that does not exist.
static void test_unusable_dwarf(const char *path) {
  const struct object_file debug = pe_debug_file(1);
  const size_t debug_info =
      SECTION_HEADERS_64 + ((size_t)DEBUG_MAX * SECTION_HEADER_SIZE);
  struct object_file file = debug;
  struct lookup result;
  uint32_t strings;

  memcpy(&strings, debug.data + COFF_SYMBOLS, sizeof strings);
  file.size = strings;
  object_file_put_text(&file, "_first", 8);
  put_symbol(&file, 0x10, 0x20);
  object_file_put_bytes(&file, debug.data + strings, debug.size - strings);
  object_file_set(&file, COFF_SYMBOL_COUNT, 1, 4);
  object_file_set(&file, debug_info + 4, 99, 2);
  result = object_file_syminfo(&file, path, IMAGE_BASE + 0x18);
  check_that("the symbols stay if the DWARF cannot be used",
             result.errors == 1 &&
                 strstr(result.message, "unrecognized DWARF version") != NULL &&
                 result.calls == 1 && strcmp(result.name, "_first") == 0);
}

// The last DWARF section ends 4 GiB behind the others: with a size_t of 32
// bits, its end must not become smaller than its start.
static void test_far_section(const char *path) {
  struct object_file file = pe_debug_file(1);
  const size_t header =
      SECTION_HEADERS_64 + ((size_t)(DEBUG_MAX - 1) * SECTION_HEADER_SIZE);
  struct lookup result;

  object_file_set(&file, header + VIRTUAL_SIZE, 0x80000010, 4);
  object_file_set(&file, header + RAW_SIZE, 0x80000010, 4);
  object_file_set(&file, header + RAW_OFFSET, 0x80000000, 4);
  result = object_file_pcinfo(&file, path, IMAGE_BASE + SECTION + 4);
  check_that("debug section behind the end of the file",
             result.calls == 0 && result.errors == 1);
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: the reader of PE/COFF files on small executables, PE32
  //   and PE32+, that the test writes: symbols, DWARF sections, a section
  //   with a similar name, and files in another format; on Windows as a
  //   single file, and also the running program. The variant "alloc"
  //   cuts the files off or changes them at each byte, and makes each
  //   allocation fail in turn.
  // Success criteria: an address inside a function gives its name and its
  //   start, image base and section included, or its file and line; a leading
  //   underscore is removed in PE32 only; a variable and an address behind
  //   the image do not count; what is
  //   missing gives one error that says so; a damaged file ends without a
  //   crash.
  // Why it matters: it shows on every system that the directory pecoff/
  //   works, also with files that no compiler makes; the other tests read
  //   programs and files of real tools.
  const uintptr_t start = IMAGE_BASE + SECTION;
  struct object_file file;
  struct lookup result;
  char path[1024];

  object_file_path(path, sizeof path, argv[0]);
  for (int flags = FILE_FLAGS_MIN; flags <= FILE_FLAGS_MAX; ++flags) {
    object_file_set_flags(flags);
    test_files(path);
  }
  object_file_set_flags(FILE_FLAGS_MIN);
  test_similar_section_name(path);
  test_section_name_out_of_range(path);
  test_unusable_dwarf(path);
  test_far_section(path);
  file.size = 0;
  object_file_put_text(&file, "\177ELF", 256);
  result = object_file_syminfo(&file, path, start);
  check_error("foreign file", &result, "not COFF");
#ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC
  test_damage(path);
  test_unused_string_table(path);
#endif

#ifdef HAVE_WINDOWS_H
  test_running_program(argv[0], main);
#endif
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
