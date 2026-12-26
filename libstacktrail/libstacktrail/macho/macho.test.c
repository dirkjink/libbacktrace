// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/platform_config.h>
#include <libstacktrail/testing/dwarf_unit.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef HAVE_MACH_O_DYLD_H

// Without the flag for a single file, the library reads the files that dyld has
// loaded, and not the given one.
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

#else  // !defined(HAVE_MACH_O_DYLD_H)

enum { FILE_FLAGS_MIN = 0 };

#endif  // !defined(HAVE_MACH_O_DYLD_H)

enum { ADDRESS = 0x4000 };

static const unsigned char build_id[17] = "0123456789abcdef";

// Append the symbols "_first" at ADDRESS, "_second" 0x20 bytes later and an
// undefined one in between, for the load command at COMMAND. "_end" follows
// because the reader reports only the start of the last symbol: nothing says
// where it ends.
static void put_symbols(struct object_file *file, int is_64, size_t command) {
  static const struct {
    uint32_t name;
    uint32_t type;
    uint32_t offset;
  } symbols[] = {
      {1, 0x0e, 0}, {8, 0x01, 0x10}, {19, 0x0e, 0x20}, {27, 0x0e, 0x30}};
  const size_t count = sizeof symbols / sizeof symbols[0];

  object_file_set(file, command, 2, 4);  // cmd: LC_SYMTAB
  object_file_set(file, command + 4, 24, 4);
  object_file_set(file, command + 8, file->size, 4);
  object_file_set(file, command + 12, count, 4);
  object_file_set(file, command + 16, file->size + (count * (is_64 ? 16 : 12)),
                  4);
  object_file_set(file, command + 20, 32, 4);  // strsize

  for (size_t i = 0; i < count; ++i) {
    object_file_put(file, symbols[i].name, 4);
    object_file_put(file, symbols[i].type, 1);
    object_file_put(file, 1, 1);  // n_sect
    object_file_put(file, 0, 2);  // n_desc
    object_file_put(file, ADDRESS + symbols[i].offset, is_64 ? 8 : 4);
  }

  object_file_put_text(file, "", 1);
  object_file_put_text(file, "_first", 7);
  object_file_put_text(file, "_undefined", 11);
  object_file_put_text(file, "_second", 8);
  object_file_put_text(file, "_end", 5);
}

// An executable with these symbols.
static struct object_file macho_file(int is_64) {
  const size_t header_size = is_64 ? 32 : 28;
  struct object_file file = {.size = 0};

  object_file_put(&file, is_64 ? 0xfeedfacf : 0xfeedface, 4);
  object_file_put(&file, 0, 4);   // cputype
  object_file_put(&file, 0, 4);   // cpusubtype
  object_file_put(&file, 2, 4);   // filetype: MH_EXECUTE
  object_file_put(&file, 1, 4);   // ncmds
  object_file_put(&file, 24, 4);  // sizeofcmds
  object_file_pad(&file, header_size + 24);
  put_symbols(&file, is_64, header_size);
  return file;
}

// The other parts of a Mach-O file: a load command with the UUID, and one
// with the DWARF sections of a unit at ADDRESS.
static struct object_file macho_debug_file(int is_64, int with_dwarf) {
  static const char *const names[DEBUG_MAX] = {
      "__debug_info",     "__debug_line",     "__debug_abbrev",
      "__debug_ranges",   "__debug_str",      "__debug_addr",
      "__debug_str_offs", "__debug_line_str", "__debug_rnglists"};
  static struct dwarf_unit_sections sections;
  const size_t word = is_64 ? 8 : 4;
  const size_t header_size = is_64 ? 32 : 28;
  const size_t segment_size = is_64 ? 72 : 56;
  const size_t section_size = is_64 ? 80 : 68;
  const size_t dwarf_size =
      with_dwarf ? segment_size + ((size_t)DEBUG_MAX * section_size) : 0;
  const size_t commands_size = 24 + dwarf_size;
  struct unit_options options = plain_unit(5, ADDRESS);
  struct object_file file = {.size = 0};
  size_t offsets[DEBUG_MAX];
  size_t first;

  memset(&sections, 0, sizeof sections);
  options.string_form = FORM_STRX1;
  options.ranges = RANGE_START_LENGTH;
  (void)add_unit(&sections, &options);

  object_file_put(&file, is_64 ? 0xfeedfacf : 0xfeedface, 4);
  object_file_put(&file, 0, 8);
  object_file_put(&file, with_dwarf ? 10 : 2, 4);  // MH_DSYM or MH_EXECUTE
  object_file_put(&file, with_dwarf ? 2 : 1, 4);   // ncmds
  object_file_put(&file, commands_size, 4);
  object_file_pad(&file, header_size);

  object_file_put(&file, 0x1b, 4);  // cmd: LC_UUID
  object_file_put(&file, 24, 4);
  object_file_put_bytes(&file, build_id, 16);
  if (!with_dwarf) {
    return file;
  }

  object_file_put(&file, is_64 ? 0x19 : 1, 4);  // cmd: LC_SEGMENT(_64)
  object_file_put(&file, dwarf_size, 4);
  object_file_put_text(&file, "__DWARF", 16);
  object_file_pad(&file, file.size + (4 * word) + 8);
  object_file_put(&file, DEBUG_MAX, 4);
  object_file_put(&file, 0, 4);
  first = file.size;
  object_file_pad(&file, header_size + commands_size);
  put_debug_sections(&file, &sections, offsets);
  for (size_t i = 0; i < (size_t)DEBUG_MAX; ++i) {
    const size_t at = first + (i * section_size);
    memcpy(file.data + at, names[i], strlen(names[i]));
    object_file_set(&file, at + 32 + word, sections.data[i].size, word);
    object_file_set(&file, at + 32 + (2 * word), offsets[i], 4);
  }
  return file;
}

// Where .debug_info is in the file above.
static size_t debug_info_offset(int is_64) {
  return is_64 ? 32 + 24 + 72 + ((size_t)DEBUG_MAX * 80)
               : 28 + 24 + 56 + ((size_t)DEBUG_MAX * 68);
}

#if LIBSTACKTRAIL_IS(CPU_X86_64)
enum { HOST_TYPE = 0x01000007 };
#elif LIBSTACKTRAIL_IS(CPU_X86)
enum { HOST_TYPE = 7 };
#elif LIBSTACKTRAIL_IS(CPU_ARM64)
enum { HOST_TYPE = 0x0100000c };
#else
enum { HOST_TYPE = 0 };
#endif

// A file with the parts FIRST and SECOND, the first one for a processor of
// FIRST_TYPE and the second one for that of the host.
static struct object_file two_parts_file(const struct object_file *first,
                                         uint32_t first_type,
                                         const struct object_file *second,
                                         int is_64, int is_swapped) {
  const uint32_t types[] = {first_type, HOST_TYPE};
  const struct object_file *const parts[] = {first, second};
  size_t offset = 256;
  struct object_file file = {.size = 0, .swap = is_swapped};

  object_file_put(&file, is_64 ? 0xcafebabf : 0xcafebabe, 4);
  object_file_put(&file, 2, 4);
  for (size_t i = 0; i < 2; ++i) {
    object_file_put(&file, types[i], 4);
    object_file_put(&file, i, 4);  // cpusubtype
    object_file_put(&file, offset, is_64 ? 8 : 4);
    object_file_put(&file, parts[i]->size, is_64 ? 8 : 4);
    object_file_pad(&file, file.size + (is_64 ? 8 : 4));
    offset += parts[i]->size;
  }
  object_file_pad(&file, 256);
  object_file_put_bytes(&file, first->data, first->size);
  object_file_put_bytes(&file, second->data, second->size);
  return file;
}

// A file with two architectures: one that no reader wants, and that of the
// host with the content of PART.
static struct object_file fat_file(const struct object_file *part, int is_64,
                                   int is_swapped) {
  const struct object_file nothing = {.size = 0};

  return two_parts_file(&nothing, 99, part, is_64, is_swapped);
}

#ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC

static void test_damage(const char *path) {
  for (int is_64 = 0; is_64 <= 1; ++is_64) {
    const struct object_file symbols = macho_file(is_64);
    const struct object_file debug = macho_debug_file(is_64, 1);

    object_file_fail_allocations(&symbols, path, ADDRESS, 1);
    object_file_fail_allocations(&debug, path, ADDRESS + 0x24, 0);
    object_file_damage(&symbols, path, ADDRESS);
    object_file_damage(&debug, path, ADDRESS + 0x24);
  }
}

#endif  // defined(LIBSTACKTRAIL_TEST_FAILING_ALLOC)

// A second section .debug_info, in place of the last section, that is behind
// the end of the file. The first one is released by then.
static void test_unreadable_second_section(const char *path) {
  for (int is_64 = 0; is_64 <= 1; ++is_64) {
    struct object_file file = macho_debug_file(is_64, 1);
    const size_t word = is_64 ? 8 : 4;
    const size_t end = debug_info_offset(is_64);
    const size_t last = end - (is_64 ? 80 : 68);
    struct lookup result;

    memset(file.data + last, 0, 16);
    memcpy(file.data + last, "__debug_info", 12);
    object_file_set(&file, last + 32 + word, 0x10, word);
    object_file_set(&file, last + 32 + (2 * word), 0x7ffff000, 4);
    result = object_file_pcinfo(&file, path, ADDRESS + 4);
    check_that("a second section that cannot be read",
               result.errors == 1 &&
                   strstr(result.message, "file too short") != NULL &&
                   result.frames[0].file[0] == '\0');
  }
}

// The symbols of a file whose DWARF has a version that does not exist: the
// load command for the UUID becomes the one for the symbols.
static void test_unusable_dwarf(const char *path) {
  for (int is_64 = 0; is_64 <= 1; ++is_64) {
    struct object_file file = macho_debug_file(is_64, 1);
    const size_t header_size = is_64 ? 32 : 28;
    struct lookup result;

    put_symbols(&file, is_64, header_size);
    object_file_set(&file, debug_info_offset(is_64) + 4, 99, 2);
    result = object_file_syminfo(&file, path, ADDRESS + 0x18);
    check_that(
        "the symbols stay if the DWARF cannot be used",
        result.errors == 1 &&
            strstr(result.message, "unrecognized DWARF version") != NULL &&
            result.calls == 1 && strcmp(result.name, "first") == 0);
  }
}

#if LIBSTACKTRAIL_IS(CPU_X86_64) || LIBSTACKTRAIL_IS(CPU_X86) || \
    LIBSTACKTRAIL_IS(CPU_ARM64)

// Of two parts for the same processor in a single file, the first one counts:
// nothing says which one is meant.
static void test_two_parts(const char *path) {
  for (int is_64 = 0; is_64 <= 1; ++is_64) {
    const struct object_file symbols = macho_file(is_64);
    const struct object_file lines = macho_debug_file(is_64, 1);
    struct object_file file;
    struct lookup result;

    file = two_parts_file(&symbols, HOST_TYPE, &lines, is_64, 0);
    result = object_file_syminfo(&file, path, ADDRESS + 0x18);
    check_symbol("the first part with symbols", &result, "first", ADDRESS);
    file = two_parts_file(&lines, HOST_TYPE, &symbols, is_64, 0);
    result = object_file_pcinfo(&file, path, ADDRESS + 4);
    check_plain_line("the first part with lines", &result);
  }
}

// A dSYM file at DEBUG_PATH with two parts for the processor of the host. The
// one with the UUID of PROGRAM counts, wherever it is.
static void test_dsym_with_two_parts(const struct object_file *program,
                                     const char *path, const char *debug_path) {
  const struct object_file right = macho_debug_file(1, 1);
  struct object_file other = right;
  struct object_file debug;
  struct lookup result;

  other.data[32 + 8] ^= 1;  // In the UUID.
  for (int is_swapped = 0; is_swapped <= 1; ++is_swapped) {
    debug = two_parts_file(&right, HOST_TYPE, &other, 0, is_swapped);
    object_file_write(&debug, debug_path);
    result = object_file_pcinfo(program, path, ADDRESS + 4);
    check_plain_line("dSYM file whose first part matches", &result);
    debug = two_parts_file(&other, HOST_TYPE, &right, 1, is_swapped);
    object_file_write(&debug, debug_path);
    result = object_file_pcinfo(program, path, ADDRESS + 4);
    check_plain_line("dSYM file whose second part matches", &result);
  }
#  ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC
  object_file_fail_allocations(program, path, ADDRESS + 0x24, 0);
  // Without the DWARF, which test_dsym() damages: that would take long.
  other = *program;
  other.data[32 + 8] ^= 1;
  debug = two_parts_file(&other, HOST_TYPE, program, 1, 0);
  object_file_damage_other(&debug, debug_path, program, path, ADDRESS + 0x24);
  other = right;
  other.data[32 + 8] ^= 1;
#  endif
  debug = two_parts_file(&other, HOST_TYPE, &other, 1, 0);
  object_file_write(&debug, debug_path);
  result = object_file_pcinfo(program, path, ADDRESS + 4);
  check_error("dSYM file without a part that matches", &result,
              "no debug info");
}

#endif

// A program with debug information and an empty symbol table at offset 0: the
// load command for the UUID becomes the one for the symbols.
static void test_empty_symbol_table(const char *path) {
  for (int is_64 = 0; is_64 <= 1; ++is_64) {
    struct object_file file = macho_debug_file(is_64, 1);
    const size_t command = is_64 ? 32 : 28;
    struct lookup result;

    object_file_set(&file, command, 2, 4);  // cmd: LC_SYMTAB
    for (size_t field = 8; field < 24; field += 4) {
      object_file_set(&file, command + field, 0, 4);
    }
    result = object_file_pcinfo(&file, path, ADDRESS + 4);
    check_plain_line("line next to an empty symbol table", &result);
    result = object_file_syminfo(&file, path, ADDRESS + 4);
    check_symbol("empty symbol table", &result, NULL, 0);
  }
}

static void test_symbols(const char *path) {
  struct object_file file;
  struct lookup result;

  for (int is_64 = 0; is_64 <= 1; ++is_64) {
    file = macho_file(is_64);
    result = object_file_syminfo(&file, path, ADDRESS + 0x18);
    check_symbol("inside the first function", &result, "first", ADDRESS);
    result = object_file_syminfo(&file, path, ADDRESS + 0x20);
    check_symbol("start of the second function", &result, "second",
                 ADDRESS + 0x20);
    result = object_file_syminfo(&file, path, ADDRESS - 1);
    check_symbol("before the first function", &result, NULL, 0);
    result = object_file_syminfo(&file, path, ADDRESS + 0x30);
    check_symbol("start of the last symbol", &result, "end", ADDRESS + 0x30);
    result = object_file_syminfo(&file, path, ADDRESS + 0x31);
    check_symbol("behind the start of the last symbol", &result, NULL, 0);
    result = object_file_pcinfo(&file, path, ADDRESS);
    check_frame("only the symbol without debug information", &result, 0, 1, "",
                0, "first");
  }

  file.size = 0;
  object_file_put_text(&file, "\177ELF", 256);
  result = object_file_syminfo(&file, path, ADDRESS);
  check_error("foreign file", &result, "not in Mach-O format");
  file = macho_file(1);
  object_file_set(&file, 12, 1, 4);  // filetype: MH_OBJECT
  result = object_file_syminfo(&file, path, ADDRESS);
  check_error("object file", &result, "not an executable");
}

static void test_lines(const char *path, int flags ATTRIBUTE_UNUSED) {
  struct object_file file;
  struct object_file fat;
  struct lookup result;

  for (int is_64 = 0; is_64 <= 1; ++is_64) {
    file = macho_debug_file(is_64, 1);
    result = object_file_pcinfo(&file, path, ADDRESS + 4);
    check_plain_line("line", &result);
    result = object_file_pcinfo(&file, path, ADDRESS + 0x24);
    check_inlined_line("inlined line", &result);
    result = object_file_syminfo(&file, path, ADDRESS);
    check_error("no symbol table", &result, "no symbol table in Mach-O");
#if LIBSTACKTRAIL_IS(CPU_X86_64) || LIBSTACKTRAIL_IS(CPU_X86) || \
    LIBSTACKTRAIL_IS(CPU_ARM64)
    for (int is_swapped = 0; is_swapped <= 1; ++is_swapped) {
      fat = fat_file(&file, is_64, is_swapped);
      result = object_file_pcinfo(&fat, path, ADDRESS + 4);
      check_plain_line("file with two architectures", &result);
    }
#  ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC
    if (flags == FILE_FLAGS_MIN) {
      fat = fat_file(&file, is_64, 0);
      object_file_fail_allocations(&fat, path, ADDRESS + 0x24, 0);
      object_file_damage(&fat, path, ADDRESS + 0x24);
    }
#  endif
#endif
#if LIBSTACKTRAIL_IS(CPU_X86_64) || LIBSTACKTRAIL_IS(CPU_X86) || \
    LIBSTACKTRAIL_IS(CPU_ARM64)
    // A file that contains itself.
    fat = fat_file(&file, is_64, 0);
    object_file_set(&fat, 8 + (is_64 ? 32 : 20) + 8, 0, is_64 ? 8 : 4);
    result = object_file_pcinfo(&fat, path, ADDRESS + 4);
    check_error("fat file with an offset of 0", &result, "out of range");
    fat = fat_file(&file, is_64, 0);
    fat = fat_file(&fat, is_64, 0);
    result = object_file_pcinfo(&fat, path, ADDRESS + 4);
    check_error("fat file inside a fat file", &result, "inside a fat file");
#endif
    // The size of so many entries of 20 bytes is 4 in 32 bits.
    fat = fat_file(&file, is_64, 0);
    object_file_set(&fat, 4, 0x0ccccccd, 4);
    result = object_file_pcinfo(&fat, path, ADDRESS + 4);
    check_that("more architectures than the file has room for",
               result.calls == 0 && result.errors > 0);
    fat = fat_file(&file, is_64, 0);
    object_file_set(&fat, 4, 1, 4);  // Without the one of the host.
    result = object_file_pcinfo(&fat, path, ADDRESS + 4);
    check_that("file without the architecture of the host",
               result.calls == 0 && result.errors > 0);
  }
}

// The debug information in <program>.dSYM/Contents/Resources/DWARF/<program>.
static void test_dsym(const char *path) {
  static const char *const directories[] = {".dSYM", ".dSYM/Contents",
                                            ".dSYM/Contents/Resources",
                                            ".dSYM/Contents/Resources/DWARF"};
  const char *slash = strrchr(path, '/');
  const char *name = slash == NULL ? path : slash + 1;
  const struct object_file program = macho_debug_file(1, 0);
  struct object_file debug = macho_debug_file(1, 1);
  char directory[4096];
  char debug_path[8192];
  struct lookup result;

  for (size_t i = 0; i < 4; ++i) {
    (void)snprintf(directory, sizeof directory, "%s%s", path, directories[i]);
    make_directory(directory);
  }
  (void)snprintf(debug_path, sizeof debug_path, "%s/%s", directory, name);
  object_file_write(&debug, debug_path);
  result = object_file_pcinfo(&program, path, ADDRESS + 4);
  check_plain_line("dSYM file", &result);
#ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC
  object_file_fail_allocations(&program, path, ADDRESS + 0x24, 0);
  object_file_damage_other(&debug, debug_path, &program, path, ADDRESS + 0x24);
#endif

#if LIBSTACKTRAIL_IS(CPU_X86_64) || LIBSTACKTRAIL_IS(CPU_X86) || \
    LIBSTACKTRAIL_IS(CPU_ARM64)
  test_dsym_with_two_parts(&program, path, debug_path);
#endif

  debug.data[32 + 8] ^= 1;  // In the UUID.
  object_file_write(&debug, debug_path);
  result = object_file_pcinfo(&program, path, ADDRESS + 4);
  check_error("dSYM file of another program", &result, "no debug info");
#ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC
  check_that("nothing is kept of the dSYM file of another program",
             object_file_kept_blocks(&program, path, ADDRESS + 4) == 1);
  {
    struct object_file unusable = macho_debug_file(1, 1);

    object_file_set(&unusable, debug_info_offset(1) + 4, 99, 2);
    object_file_write(&unusable, debug_path);
    check_that("nothing is kept of a dSYM file with unusable DWARF",
               object_file_kept_blocks(&program, path, ADDRESS + 4) == 1);
  }
#endif

  // A damaged dSYM file, and a program with symbols: macho_file() with the
  // load command for the UUID in front of the one for the symbols.
  {
    const struct object_file symbols = macho_file(1);
    struct object_file with_uuid = program;

    object_file_set(&with_uuid, 16, 2, 4);   // ncmds
    object_file_set(&with_uuid, 20, 48, 4);  // sizeofcmds
    object_file_put_bytes(&with_uuid, symbols.data + 32, symbols.size - 32);
    object_file_set(&with_uuid, 56 + 8, 56 + 24, 4);  // symoff
    object_file_set(&with_uuid, 56 + 16, 56 + 24 + (4 * 16), 4);
    debug.data[0] ^= 0x80;
    object_file_write(&debug, debug_path);
    result = object_file_syminfo(&with_uuid, path, ADDRESS + 0x18);
    check_that("damaged dSYM file is reported and the program is used",
               result.errors == 1 &&
                   strstr(result.message, "not in Mach-O format") != NULL &&
                   result.calls == 1 && strcmp(result.name, "first") == 0);
  }
  object_file_remove(debug_path);
  for (size_t i = 4; i > 0; --i) {
    (void)snprintf(directory, sizeof directory, "%s%s", path,
                   directories[i - 1]);
    object_file_remove(directory);
  }
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: the reader of Mach-O files on small executables, 32-bit
  //   and 64-bit, that the test writes: symbols, DWARF sections, files with
  //   two architectures, a section that is there twice, dSYM files and files in
  //   another format; on macOS as a single file, and also the running program.
  //   The variant "alloc" cuts the files off or changes them at each byte, and
  //   makes each allocation fail in turn.
  // Success criteria: an address inside a function gives its name without
  //   the underscore and its start, or its file and line; of two parts for
  //   the same processor the one with the right UUID counts, otherwise the
  //   first one; an undefined
  //   symbol and a dSYM file with another UUID do not count; a damaged dSYM
  //   file does not hide the symbols of the program; what is missing gives
  //   one error that says so; a damaged file ends without a crash.
  // Why it matters: it shows on every system that the directory macho/ works,
  //   also with files that no compiler makes; the other tests read programs
  //   and files of real tools. The names of functions without debug
  //   information come from the symbols.
  char path[1024];

  object_file_path(path, sizeof path, argv[0]);
  for (int flags = FILE_FLAGS_MIN; flags <= FILE_FLAGS_MAX; ++flags) {
    object_file_set_flags(flags);
    test_symbols(path);
    test_lines(path, flags);
    test_empty_symbol_table(path);
#if LIBSTACKTRAIL_IS(CPU_X86_64) || LIBSTACKTRAIL_IS(CPU_X86) || \
    LIBSTACKTRAIL_IS(CPU_ARM64)
    test_two_parts(path);
#endif
  }
  object_file_set_flags(FILE_FLAGS_MIN);
  test_unusable_dwarf(path);
  test_unreadable_second_section(path);
  test_dsym(path);
#ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC
  test_damage(path);
#endif
#ifdef HAVE_MACH_O_DYLD_H
  test_running_program(argv[0], main);
#endif
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
