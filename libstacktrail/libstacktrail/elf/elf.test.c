// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/private/platform_config.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/testing/dwarf_unit.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef HAVE_READLINK
#  include <unistd.h>
#endif
#ifdef HAVE_DL_ITERATE_PHDR
#  ifdef HAVE_LINK_H
#    include <link.h>
#  endif
#  ifdef HAVE_SYS_LINK_H
#    include <sys/link.h>
#  endif
#endif

#if STACKTRAIL_ELF_SIZE == 64
enum { IS_64 = 1 };
#else
enum { IS_64 = 0 };
#endif

enum {
  WORD = IS_64 ? 8 : 4,
  HEADER_SIZE = IS_64 ? 64 : 52,
  SECTION_SIZE = IS_64 ? 64 : 40,
  // Offsets in the header.
  HEADER_TYPE = 16,
  HEADER_SECTIONS = IS_64 ? 40 : 32,
  HEADER_FLAGS = IS_64 ? 48 : 36,
  HEADER_COUNT = IS_64 ? 60 : 48,
  HEADER_NAMES = IS_64 ? 62 : 50,
  // Offsets in a section header.
  SECTION_OFFSET = IS_64 ? 24 : 16,
  SECTION_LENGTH = IS_64 ? 32 : 20,
  SECTION_LINK = IS_64 ? 40 : 24,

  PROGBITS = 1,
  SYMTAB = 2,
  STRTAB = 3,
  NOTE = 7,
  DYNSYM = 11,
  FLAG_ALLOC = 2,
  FLAG_COMPRESSED = 0x800,

  MACHINE_PPC64 = 21,
  MAX_SECTIONS = 16,
  TEXT = 0x10000,
};

// A file in the making: its content and its section headers.
struct elf_file {
  struct object_file file;
  struct object_file names;
  struct object_file headers;
  size_t count;
};

#ifdef HAVE_DL_ITERATE_PHDR

// What the system lists first: the program, which most systems give no name.
static const char *program_name = "";
static uintptr_t program_address;
static int omit_program;
// The file that is loaded in addition to the program, or NULL, and its address.
static const char *module_path;
static uintptr_t module_address;

// The library is built with this name instead of dl_iterate_phdr(), so that
// it reads the files of the test and not the test program and its libraries.
extern int libstacktrail_test_modules(int (*callback)(struct dl_phdr_info *,
                                                      size_t, void *),
                                      void *data);
int libstacktrail_test_modules(int (*callback)(struct dl_phdr_info *, size_t,
                                               void *),
                               void *data) {
  struct dl_phdr_info info;
  int status;

  if (omit_program) {
    return 0;
  }
  memset(&info, 0, sizeof info);
  info.dlpi_name = program_name;
  info.dlpi_addr = program_address;
  status = callback(&info, sizeof info, data);
  if (status != 0 || module_path == NULL) {
    return status;
  }
  info.dlpi_name = module_path;
  info.dlpi_addr = module_address;
  return callback(&info, sizeof info, data);
}

#endif  // defined(HAVE_DL_ITERATE_PHDR)

static void add_section(struct elf_file *elf, const char *name, uint32_t type,
                        uint64_t flags, uint64_t address, uint32_t link,
                        const void *content, size_t size) {
  object_file_put(&elf->headers, object_file_put_string(&elf->names, name), 4);
  object_file_put(&elf->headers, type, 4);
  object_file_put(&elf->headers, flags, WORD);
  object_file_put(&elf->headers, address, WORD);
  object_file_put(&elf->headers, elf->file.size, WORD);
  object_file_put(&elf->headers, size, WORD);
  object_file_put(&elf->headers, link, 4);
  object_file_put(&elf->headers, 0, 4);
  object_file_put(&elf->headers, 1, WORD);
  object_file_put(&elf->headers, 0, WORD);
  object_file_put_bytes(&elf->file, content, size);
  object_file_pad(&elf->file, (elf->file.size + 7) & ~(size_t)7);
  ++elf->count;
}

static void begin_file(struct elf_file *elf, uint32_t machine) {
  memset(elf, 0, sizeof *elf);
  object_file_put_text(&elf->file, "\177ELF", 4);
  object_file_put(&elf->file, IS_64 ? 2 : 1, 1);
  object_file_put(&elf->file, LIBSTACKTRAIL_IS(ORDER_BIG) ? 2 : 1, 1);
  object_file_put(&elf->file, 1, 1);
  object_file_pad(&elf->file, 16);
  object_file_put(&elf->file, 2, 2);  // ET_EXEC
  object_file_put(&elf->file, machine, 2);
  object_file_put(&elf->file, 1, 4);
  object_file_pad(&elf->file, 64);
  object_file_pad(&elf->headers, SECTION_SIZE);
  elf->count = 1;
  (void)object_file_put_string(&elf->names, "");
  add_section(elf, ".text", PROGBITS, FLAG_ALLOC, TEXT, 0, "", 0);
}

static struct object_file end_file(struct elf_file *elf) {
  struct object_file names;

  (void)object_file_put_string(&elf->names, ".shstrtab");
  names = elf->names;
  names.size -= sizeof ".shstrtab";
  elf->names = names;
  add_section(elf, ".shstrtab", STRTAB, 0, 0, 0, names.data,
              names.size + sizeof ".shstrtab");
  object_file_set(&elf->file, HEADER_SECTIONS, elf->file.size, WORD);
  object_file_set(&elf->file, HEADER_COUNT, elf->count, 2);
  object_file_set(&elf->file, HEADER_NAMES, elf->count - 1, 2);
  object_file_put_bytes(&elf->file, elf->headers.data, elf->headers.size);
  return elf->file;
}

static void put_symbol(struct object_file *symbols, size_t name, uint64_t value,
                       uint64_t size, uint32_t type, uint32_t section) {
  object_file_put(symbols, name, 4);
  if (!IS_64) {
    object_file_put(symbols, value, 4);
    object_file_put(symbols, size, 4);
  }
  object_file_put(symbols, type, 1);
  object_file_put(symbols, 0, 1);
  object_file_put(symbols, section, 2);
  if (IS_64) {
    object_file_put(symbols, value, 8);
    object_file_put(symbols, size, 8);
  }
}

// The functions "first" at 0x10 and "second" at 0x40 with a size of 0x20,
// and symbols that do not count: an undefined one and one without a type.
static void add_symbols(struct elf_file *elf, uint32_t type, uint64_t base) {
  struct object_file symbols = {.size = 0};
  struct object_file names = {.size = 0};

  (void)object_file_put_string(&names, "");
  put_symbol(&symbols, 0, 0, 0, 0, 0);
  put_symbol(&symbols, object_file_put_string(&names, "undefined"), 0, 0, 2, 0);
  put_symbol(&symbols, object_file_put_string(&names, "no_type"), base + 0x10,
             0x20, 0, 1);
  put_symbol(&symbols, object_file_put_string(&names, "first"), base + 0x10,
             0x20, 2, 1);
  put_symbol(&symbols, object_file_put_string(&names, "second"), base + 0x40,
             0x20, 2, 1);
  add_section(elf, type == SYMTAB ? ".symtab" : ".dynsym", type, 0, 0,
              (uint32_t)elf->count + 1, symbols.data, symbols.size);
  add_section(elf, ".strtab", STRTAB, 0, 0, 0, names.data, names.size);
}

static const char *const dwarf_names[DEBUG_MAX] = {
    ".debug_info",        ".debug_line",     ".debug_abbrev",
    ".debug_ranges",      ".debug_str",      ".debug_addr",
    ".debug_str_offsets", ".debug_line_str", ".debug_rnglists"};

static void add_dwarf(struct elf_file *elf,
                      const struct dwarf_unit_sections *sections) {
  for (size_t i = 0; i < (size_t)DEBUG_MAX; ++i) {
    if (sections->data[i].size != 0) {
      add_section(elf, dwarf_names[i], PROGBITS, 0, 0, 0,
                  sections->data[i].data, sections->data[i].size);
    }
  }
}

static void add_plain_unit(struct elf_file *elf) {
  static struct dwarf_unit_sections sections;
  struct unit_options options = plain_unit(5, TEXT);

  memset(&sections, 0, sizeof sections);
  options.string_form = FORM_STRX1;
  options.ranges = RANGE_START_LENGTH;
  options.address_size = WORD;
  (void)add_unit(&sections, &options);
  add_dwarf(elf, &sections);
}

static struct object_file symbols_file(void) {
  struct elf_file elf;

  begin_file(&elf, 0);
  add_symbols(&elf, SYMTAB, TEXT);
  return end_file(&elf);
}

static struct object_file debug_file(void) {
  struct elf_file elf;

  begin_file(&elf, 0);
  add_plain_unit(&elf);
  return end_file(&elf);
}

// A program with one more section, without debug information.
static struct object_file link_file(const char *name, uint32_t type,
                                    const struct object_file *content) {
  struct elf_file elf;

  begin_file(&elf, 0);
  add_section(&elf, name, type, 0, 0, 0, content->data, content->size);
  return end_file(&elf);
}

static void check_second(const char *test, const struct object_file *file,
                         const char *path) {
  const struct lookup result = object_file_syminfo(file, path, TEXT + 0x48);
  check_symbol(test, &result, "second", TEXT + 0x40);
}

static void test_symbols(const char *path) {
  struct object_file file = symbols_file();
  struct elf_file elf;
  struct lookup result;

  result = object_file_syminfo(&file, path, TEXT + 0x18);
  check_symbol("inside the first function", &result, "first", TEXT + 0x10);
  check_that("size of the first function", result.size == 0x20);
  check_second("second function", &file, path);
  result = object_file_syminfo(&file, path, TEXT + 0x34);
  check_symbol("between the functions", &result, NULL, 0);
  result = object_file_pcinfo(&file, path, TEXT + 0x18);
  check_frame("only the symbol without debug information", &result, 0, 1, "", 0,
              "first");
  result = object_file_pcinfo(&file, path, TEXT + 0x34);
  check_frame("neither symbol nor debug information", &result, 0, 1, "", 0, "");

  begin_file(&elf, 0);
  add_section(&elf, ".symtab", SYMTAB, 0, 0, 3, "", 0);
  add_section(&elf, ".strtab", STRTAB, 0, 0, 0, "", 1);
  file = end_file(&elf);
  result = object_file_syminfo(&file, path, TEXT + 0x18);
  check_symbol("empty symbol table", &result, NULL, 0);

  begin_file(&elf, 0);
  add_symbols(&elf, DYNSYM, TEXT);
  file = end_file(&elf);
  check_second("dynamic symbols", &file, path);
}

static void test_lines(const char *path) {
  const struct object_file file = debug_file();
  struct lookup result;

  result = object_file_pcinfo(&file, path, TEXT + 4);
  check_plain_line("line", &result);
  result = object_file_pcinfo(&file, path, TEXT + 0x24);
  check_inlined_line("inlined line", &result);
  result = object_file_syminfo(&file, path, TEXT);
  check_error("no symbol table", &result, "no symbol table in ELF");
}

// Let the reader add FILE to THREAD_STATE and return its lookup function.
static fileline initialize(struct stacktrail_state *thread_state,
                           const struct object_file *file, const char *path,
                           struct lookup *result) {
  fileline fileline_fn = NULL;
  int descriptor;

  object_file_write(file, path);
  descriptor = stacktrail_open(path, lookup_on_error, result, NULL);
  check_that("initialize a state",
             descriptor >= 0 &&
                 stacktrail_initialize(thread_state, path, descriptor,
                                       lookup_on_error, result, &fileline_fn));
  object_file_remove(path);
  return fileline_fn;
}

// Two threads initialize a state at once. The one that found no line numbers
// is the last to store its function.
static void test_late_thread(const char *path) {
  const struct object_file symbols = symbols_file();
  const struct object_file debug = debug_file();
  struct stacktrail_state *thread_state;
  struct lookup result;
  fileline late;

  memset(&result, 0, sizeof result);
  thread_state = stacktrail_create_state(path, 0, lookup_on_error, &result);
  if (thread_state == NULL) {
    check_that("create a state", 0);
    return;
  }
  late = initialize(thread_state, &symbols, path, &result);
  thread_state->fileline_fn = initialize(thread_state, &debug, path, &result);
  thread_state->fileline_fn = late;
  (void)stacktrail_pcinfo(thread_state, TEXT + 4, lookup_on_frame,
                          lookup_on_error, &result);
  check_plain_line("line numbers that another thread found", &result);
}

// Append SIZE bytes at DATA as a zlib stream with one stored block.
static void put_zlib(struct object_file *file, const unsigned char *data,
                     size_t size) {
  uint32_t low = 1;
  uint32_t high = 0;

  for (size_t i = 0; i < size; ++i) {
    low = (low + data[i]) % 65521;
    high = (high + low) % 65521;
  }
  object_file_put(file, 0x78, 1);
  object_file_put(file, 0x01, 1);
  object_file_put(file, 1, 1);  // The last block, stored.
  object_file_put(file, size & 0xff, 1);
  object_file_put(file, size >> 8, 1);
  object_file_put(file, ~size & 0xff, 1);
  object_file_put(file, (~size >> 8) & 0xff, 1);
  object_file_put_bytes(file, data, size);
  object_file_put(file, high >> 8, 1);
  object_file_put(file, high & 0xff, 1);
  object_file_put(file, low >> 8, 1);
  object_file_put(file, low & 0xff, 1);
}

// The sections of add_plain_unit(), compressed as the linker does it: with a
// header of the ELF standard, or in the older format of GNU.
static struct object_file compressed_file(int is_gnu, int version) {
  static struct dwarf_unit_sections sections;
  struct unit_options options = plain_unit(5, TEXT);
  struct elf_file elf;

  memset(&sections, 0, sizeof sections);
  options.address_size = WORD;
  (void)add_unit(&sections, &options);
  object_file_set(&sections.data[DEBUG_INFO], 4, (uint64_t)version, 2);
  begin_file(&elf, 0);
  for (size_t i = 0; i < (size_t)DEBUG_MAX; ++i) {
    const struct object_file *section = &sections.data[i];
    struct object_file content = {.size = 0};
    char name[32];

    if (section->size == 0) {
      continue;
    }
    if (is_gnu) {
      object_file_put_text(&content, "ZLIB", 4);
      for (int shift = 56; shift >= 0; shift -= 8) {
        object_file_put(&content, (uint64_t)section->size >> shift & 0xff, 1);
      }
      (void)snprintf(name, sizeof name, ".z%s", dwarf_names[i] + 1);
    } else {
      object_file_put(&content, 1, WORD);  // ELFCOMPRESS_ZLIB, reserved
      object_file_put(&content, section->size, WORD);
      object_file_put(&content, 1, WORD);
      (void)snprintf(name, sizeof name, "%s", dwarf_names[i]);
    }
    put_zlib(&content, section->data, section->size);
    add_section(&elf, name, PROGBITS, is_gnu ? 0 : FLAG_COMPRESSED, 0, 0,
                content.data, content.size);
  }
  return end_file(&elf);
}

static void test_compressed(const char *path) {
  for (int is_gnu = 0; is_gnu <= 1; ++is_gnu) {
    const struct object_file file = compressed_file(is_gnu, 5);
    struct lookup result;

    result = object_file_pcinfo(&file, path, TEXT + 4);
    check_plain_line("line in compressed sections", &result);
    result = object_file_pcinfo(&file, path, TEXT + 0x24);
    check_inlined_line("inlined line in compressed sections", &result);
  }
}

#if !LIBSTACKTRAIL_IS(DOS_PATHS)

// The number that object_file_set() has written.
static size_t get_number(const struct object_file *file, size_t offset,
                         size_t width) {
  size_t value = 0;

  for (size_t i = 0; i < width; ++i) {
    const size_t at = LIBSTACKTRAIL_IS(ORDER_BIG) ? i : width - 1 - i;
    value = value << 8 | file->data[offset + at];
  }
  return value;
}

// The first debug section is so far behind the others that the reader takes
// each one alone. The file has a hole in between, which Windows would fill.
static void test_distant_sections(const char *path) {
  static const char *const tests[] = {"distant section",
                                      "distant section, zlib-gabi",
                                      "distant section, zlib-gnu"};
  enum { DISTANT = 0x20010000, INDEX = 2 };  // 0 is empty, 1 is .text.

  for (size_t i = 0; i < sizeof tests / sizeof tests[0]; ++i) {
    struct object_file file =
        i == 0 ? debug_file() : compressed_file(i == 2, 5);
    const size_t count = get_number(&file, HEADER_COUNT, 2);
    const size_t header = file.size - ((count - INDEX) * SECTION_SIZE);
    // The sections are in the order of their headers, with .text empty.
    const size_t offset = 64;
    const size_t size = get_number(&file, header + SECTION_LENGTH, WORD);
    unsigned char content[sizeof file.data];
    struct lookup result;
    FILE *stream;

    memcpy(content, file.data + offset, size);
    memset(file.data + offset, 0xff, size);
    object_file_set(&file, header + SECTION_OFFSET, DISTANT, WORD);
    object_file_write(&file, path);
    stream = fopen(path, "r+b");
    if (stream == NULL || fseek(stream, DISTANT, SEEK_SET) != 0 ||
        fwrite(content, 1, size, stream) != size || fclose(stream) != 0) {
      perror(path);
      exit(EXIT_FAILURE);
    }
    result = path_pcinfo(path, TEXT + 4);
    check_plain_line(tests[i], &result);
    result = path_pcinfo(path, TEXT + 0x24);
    check_inlined_line(tests[i], &result);
    object_file_remove(path);
  }
}

#endif  // !LIBSTACKTRAIL_IS(DOS_PATHS)

// A compressed section that the reader cannot use counts as empty: the
// program has no debug information then, and nothing else happens.
static void test_unusable_compression(const char *path) {
  struct object_file content = {.size = 0};
  struct object_file file;
  struct elf_file elf;
  struct lookup result;

  for (int i = 0; i < 4; ++i) {
    static const char *const tests[] = {
        "compressed section without contents behind its header",
        "unknown kind of compression", "section shorter than its header",
        "damaged zstd section"};
    const uint64_t kinds[] = {1, 77, 1, 2};

    content.size = 0;
    object_file_put(&content, kinds[i], WORD);
    object_file_put(&content, 0x40, WORD);
    object_file_put(&content, 1, WORD);
    object_file_pad(&content, content.size + (i == 0 ? 0 : 0x20));
    if (i == 2) {
      content.size = (size_t)2 * WORD;
    }
    begin_file(&elf, 0);
    add_symbols(&elf, SYMTAB, TEXT);
    add_section(&elf, ".debug_info", PROGBITS, FLAG_COMPRESSED, 0, 0,
                content.data, content.size);
    file = end_file(&elf);
    result = object_file_pcinfo(&file, path, TEXT + 0x48);
    check_frame(tests[i], &result, 0, 1, "", 0, "second");
  }
}

// Symbols, and DWARF in a version that does not exist.
static struct object_file unusable_dwarf_file(void) {
  static struct dwarf_unit_sections sections;
  struct unit_options options = plain_unit(4, TEXT);
  struct elf_file elf;

  memset(&sections, 0, sizeof sections);
  options.address_size = WORD;
  (void)add_unit(&sections, &options);
  object_file_set(&sections.data[DEBUG_INFO], 4, 99, 2);
  begin_file(&elf, 0);
  add_symbols(&elf, SYMTAB, TEXT);
  add_dwarf(&elf, &sections);
  return end_file(&elf);
}

static void check_unusable_dwarf(const char *path) {
  const struct object_file file = unusable_dwarf_file();
  struct lookup result;

  result = object_file_syminfo(&file, path, TEXT + 0x48);
  check_that("the symbols stay if the DWARF cannot be used",
             result.errors == 1 &&
                 strstr(result.message, "unrecognized DWARF version") != NULL &&
                 result.calls == 1 && strcmp(result.name, "second") == 0);
  result = object_file_pcinfo(&file, path, TEXT + 0x48);
  check_that("a line has the name of the symbol then",
             result.errors == 1 && result.calls == 1 &&
                 result.frames[0].file[0] == '\0' &&
                 strcmp(result.frames[0].function, "second") == 0);
}

#ifdef HAVE_DL_ITERATE_PHDR

// The loaded modules are still read if the DWARF of the program is unusable.
static void test_module_of_unusable_program(const char *path) {
  const struct object_file module = debug_file();
  const struct object_file program = unusable_dwarf_file();
  struct lookup result;
  char name[4200];

  (void)snprintf(name, sizeof name, "%s.module", path);
  object_file_write(&module, name);
  module_path = name;
  result = object_file_pcinfo(&program, path, TEXT + 4);
  check_that(
      "lines of a module next to a program with unusable DWARF",
      result.errors == 1 && result.calls == 1 && result.frames[0].line == 10);
  module_path = NULL;
  object_file_remove(name);
}

// A program with symbols and a loaded module that has only DWARF.
static void test_module(const char *path) {
  const struct object_file module = debug_file();
  const struct object_file program = symbols_file();
  struct lookup result;
  char name[4200];

  (void)snprintf(name, sizeof name, "%s.module", path);
  object_file_write(&module, name);
  module_path = name;
  check_second("symbols of the program with a module", &program, path);
  result = object_file_pcinfo(&program, path, TEXT + 4);
  check_plain_line("lines of the module", &result);
  module_path = NULL;
  object_file_remove(name);
}

// Even a successful iteration need not have supplied a load address.
static void test_missing_program(const char *path) {
  struct object_file program = symbols_file();
  struct lookup result = {0};
  struct stacktrail_state *test_state;
  fileline lines = NULL;
  int descriptor;

  object_file_set(&program, HEADER_TYPE, 3, 2);  // ET_DYN
  object_file_write(&program, path);
  test_state = stacktrail_create_state(path, 0, lookup_on_error, &result);
  descriptor = stacktrail_open(path, lookup_on_error, &result, NULL);
  check_that("open the PIE", descriptor >= 0 && test_state != NULL);
  if (descriptor >= 0 && test_state != NULL) {
    omit_program = 1;
    check_that("the load address is missing",
               !stacktrail_initialize(test_state, path, descriptor,
                                      lookup_on_error, &result, &lines));
    omit_program = 0;
    check_error("no callback for the PIE", &result, "load address");
#  ifdef HAVE_FCNTL
    check_that("the PIE was closed",
               fcntl(descriptor, F_GETFD) == -1 && errno == EBADF);
#  endif
  }
  object_file_remove(path);
}

// A program whose name in the list of modules leads to another file: musl gives
// the path of the start, which can be relative.
static void test_program_with_name(const char *path) {
  const struct object_file other = debug_file();
  struct object_file program = symbols_file();
  struct lookup result;
  char name[4200];

  (void)snprintf(name, sizeof name, "%s.other", path);
  object_file_write(&other, name);
  program_name = name;
  result = object_file_syminfo(&program, path, TEXT + 0x48);
  check_symbol("program with a name in the list of modules", &result, "second",
               TEXT + 0x40);
  result = object_file_pcinfo(&program, path, TEXT + 0x48);
  check_frame("the other file does not count", &result, 0, 1, "", 0, "second");

  object_file_set(&program, HEADER_TYPE, 3, 2);  // ET_DYN
  program_address = 0x100000;
  result = object_file_syminfo(&program, path, program_address + TEXT + 0x48);
  check_symbol("position-independent program with a name", &result, "second",
               program_address + TEXT + 0x40);
  result = object_file_pcinfo(&program, path, program_address + TEXT + 0x48);
  check_frame("the other file does not count for it", &result, 0, 1, "", 0,
              "second");
  program_name = "";
  program_address = 0;
  object_file_remove(name);
}

#endif  // defined(HAVE_DL_ITERATE_PHDR)

// A position-independent program at the addresses in the file, and a loaded
// module that does not count.
static void test_file_only(const char *path, int flags) {
  const struct object_file module = debug_file();
  struct object_file program = symbols_file();
  struct lookup result;
  char name[4200];

  (void)snprintf(name, sizeof name, "%s.module", path);
  object_file_write(&module, name);
  object_file_set(&program, HEADER_TYPE, 3, 2);  // ET_DYN
#ifdef HAVE_DL_ITERATE_PHDR
  module_path = name;
  module_address = 0x100000;
#endif
  object_file_set_flags(flags | STACKTRAIL_FLAG_FILE_ONLY);
  check_second("single position-independent file", &program, path);
  result = object_file_syminfo(&program, path, 0x100000 + TEXT + 0x48);
  check_symbol("not at the address of the program", &result, NULL, 0);
  result = object_file_pcinfo(&program, path, 0x100000 + TEXT + 4);
  check_frame("not the lines of a loaded module", &result, 0, 1, "", 0, "");
#ifdef HAVE_DL_ITERATE_PHDR
  module_path = NULL;
  module_address = 0;
#endif
  object_file_remove(name);
}

static void check_changed(const char *message, const struct object_file *file,
                          const char *path, size_t offset, uint64_t value,
                          size_t width) {
  struct object_file changed = *file;
  struct lookup result;

  object_file_set(&changed, offset, value, width);
  result = object_file_syminfo(&changed, path, TEXT + 0x18);
  check_error(message, &result, message);
}

// The sections of symbols_file(): 1 .text, 2 .symtab, 3 .strtab, 4 .shstrtab.
static void test_errors(const char *path) {
  const struct object_file file = symbols_file();
  const size_t headers = file.size - ((size_t)5 * SECTION_SIZE);
  const size_t symtab = headers + ((size_t)2 * SECTION_SIZE);
  const size_t strtab = headers + ((size_t)3 * SECTION_SIZE);
  const size_t names = headers + ((size_t)4 * SECTION_SIZE);
  struct object_file debug = debug_file();
  struct lookup result;

  check_changed("is not ELF", &file, path, 0, 0, 1);
  check_changed("unrecognized ELF version", &file, path, 6, 2, 1);
  check_changed("unexpected ELF class", &file, path, 4, IS_64 ? 1 : 2, 1);
  check_changed("unknown endianness", &file, path, 5, 3, 1);
  check_changed("string table index out of range", &file, path, HEADER_NAMES, 9,
                2);
  check_changed("section name out of range", &file, path, symtab, 0xffff, 4);
  check_changed("section names are not terminated", &file, path,
                names + SECTION_LENGTH, 3, WORD);
  check_changed("strtab link out of range", &file, path, symtab + SECTION_LINK,
                9, 4);
  check_changed("symbol string index out of range", &file, path,
                strtab + SECTION_LENGTH, 1, WORD);
  check_changed("symbol names are not terminated", &file, path,
                strtab + SECTION_LENGTH, 3, WORD);
  check_changed("file too short", &file, path, symtab + SECTION_OFFSET, 0x10000,
                WORD);

  {
    struct object_file changed = file;

    object_file_set(&changed, HEADER_COUNT, 0, 2);
    object_file_set(&changed, HEADER_SECTIONS, 0, WORD);
    result = object_file_syminfo(&changed, path, TEXT + 0x18);
    check_error("no section headers", &result, "no section headers");
  }

  {
    // Two sections whose ends are 4 GiB apart: with a size_t of 32 bits, the
    // end of the second one must not become smaller than its start.
    struct object_file changed = debug;
    const size_t last =
        debug.size - ((size_t)2 * SECTION_SIZE) + SECTION_OFFSET;

    object_file_set(&changed, last, 0x80000000, WORD);
    object_file_set(&changed, last + (SECTION_LENGTH - SECTION_OFFSET),
                    0x80000010, WORD);
    result = object_file_pcinfo(&changed, path, TEXT + 4);
    check_that("debug section behind the end of the file",
               result.calls == 0 && result.errors == 1);
#if STACKTRAIL_ELF_SIZE == 64
    // The largest sizes that the end of a section allows.
    for (size_t i = 0; i < (size_t)DEBUG_MAX; ++i) {
      const size_t offset = last - (i * SECTION_SIZE);
      object_file_set(&changed, offset, 0x40, WORD);
      object_file_set(&changed, offset + (SECTION_LENGTH - SECTION_OFFSET),
                      INT64_MAX - 0x40, WORD);
      result = object_file_pcinfo(&changed, path, TEXT + 4);
      check_that("debug sections with the largest size",
                 result.calls == 0 && result.errors == 1);
    }
#endif
  }

  // The first section with debug information, behind .text.
  object_file_set(
      &debug, debug.size - (DEBUG_MAX * (size_t)SECTION_SIZE) + SECTION_OFFSET,
      0, WORD);
  result = object_file_pcinfo(&debug, path, TEXT);
  check_error("debug section at the start of the file", &result,
              "debug section out of range");
}

// Counts that do not fit into the header are in the first section header.
static void test_extended_numbers(const char *path) {
  struct object_file file = symbols_file();
  const size_t headers = file.size - ((size_t)5 * SECTION_SIZE);

  object_file_set(&file, HEADER_COUNT, 0, 2);
  object_file_set(&file, HEADER_NAMES, 0xffff, 2);  // SHN_XINDEX
  object_file_set(&file, headers + SECTION_LENGTH, 5, WORD);
  object_file_set(&file, headers + SECTION_LINK, 4, 4);
  check_second("extended numbers", &file, path);
  object_file_set(&file, headers + SECTION_LINK, 0xff00 + 0x100 + 9, 4);
  check_changed("string table index out of range", &file, path, 24, 0, 1);
}

// On PowerPC64 with the old ABI, a symbol is the address of a descriptor in
// .opd, which starts with the address of the code.
static void test_function_descriptors(const char *path) {
  struct elf_file elf;
  struct object_file descriptors = {.size = 0};
  struct object_file file;
  struct lookup result;

  object_file_pad(&descriptors, 0x10);
  object_file_put(&descriptors, TEXT + 0x810, WORD);
  object_file_pad(&descriptors, 0x40);
  object_file_put(&descriptors, TEXT + 0x840, WORD);
  begin_file(&elf, MACHINE_PPC64);
  add_symbols(&elf, SYMTAB, 0x20000);
  add_section(&elf, ".opd", PROGBITS, FLAG_ALLOC, 0x20000, 0, descriptors.data,
              descriptors.size);
  file = end_file(&elf);
  result = object_file_syminfo(&file, path, TEXT + 0x818);
  check_symbol("function descriptor", &result, "first", TEXT + 0x810);
  // The second one is cut off, so that its symbol keeps its own address.
  object_file_set(
      &file, file.size - (size_t)((size_t)2 * SECTION_SIZE) + SECTION_LENGTH,
      0x42, WORD);
  result = object_file_syminfo(&file, path, 0x20048);
  check_symbol("function descriptor that is cut off", &result, "second",
               0x20040);
}

static uint32_t crc32_of(const struct object_file *file) {
  uint32_t crc = 0xffffffff;

  for (size_t i = 0; i < file->size; ++i) {
    crc ^= file->data[i];
    for (int bit = 0; bit < 8; ++bit) {
      crc = (crc >> 1) ^ ((crc & 1) != 0 ? 0xedb88320 : 0);
    }
  }
  return ~crc;
}

static const char *base_name(const char *path) {
  const char *slash = strrchr(path, '/');
  return slash == NULL ? path : slash + 1;
}

// A debug file with the right name that cannot be read does not hide what the
// program itself has.
static void test_damaged_debug_file(const char *path) {
  struct object_file debug = symbols_file();
  struct object_file link = {.size = 0};
  struct object_file program;
  struct elf_file elf;
  struct lookup result;
  char debug_path[4200];

  object_file_set(&debug, HEADER_NAMES, 9, 2);
  (void)snprintf(debug_path, sizeof debug_path, "%s.debug", path);
  (void)object_file_put_string(&link, base_name(debug_path));
  object_file_pad(&link, (link.size + 3) & ~(size_t)3);
  object_file_put(&link, crc32_of(&debug), 4);
  begin_file(&elf, 0);
  add_section(&elf, ".gnu_debuglink", PROGBITS, 0, 0, 0, link.data, link.size);
  add_symbols(&elf, SYMTAB, TEXT);
  program = end_file(&elf);

  object_file_write(&debug, debug_path);
  result = object_file_syminfo(&program, path, TEXT + 0x48);
  check_that("damaged debug file is reported and the program is used",
             result.errors == 1 &&
                 strstr(result.message, "string table index") != NULL &&
                 result.calls == 1 && strcmp(result.name, "second") == 0);
  object_file_remove(debug_path);
}

// A debug file with symbols only does not hide the DWARF of the program.
static void test_debug_file_without_dwarf(const char *path) {
  const struct object_file debug = symbols_file();
  struct object_file link = {.size = 0};
  struct object_file program;
  struct elf_file elf;
  struct lookup result;
  char debug_path[4200];

  (void)snprintf(debug_path, sizeof debug_path, "%s.debug", path);
  (void)object_file_put_string(&link, base_name(debug_path));
  object_file_pad(&link, (link.size + 3) & ~(size_t)3);
  object_file_put(&link, crc32_of(&debug), 4);
  begin_file(&elf, 0);
  add_section(&elf, ".gnu_debuglink", PROGBITS, 0, 0, 0, link.data, link.size);
  add_plain_unit(&elf);
  program = end_file(&elf);

  object_file_write(&debug, debug_path);
  check_second("symbols of a debug file without DWARF", &program, path);
  result = object_file_pcinfo(&program, path, TEXT + 4);
  check_plain_line("DWARF of the program next to such a file", &result);
  object_file_remove(debug_path);
}

#ifdef HAVE_READLINK

// PATH is a link to a link to PROGRAM, by a relative and by a long absolute
// name. DEBUG is only next to the program itself, in a directory of its own.
static void test_symbolic_links(const char *path,
                                const struct object_file *program,
                                const struct object_file *debug) {
  struct lookup result;
  char current[2048];
  char directory[4200];
  char dots[(2 * 100) + 1];
  char target[8800];
  char debug_path[8800];
  char middle[4200];

  if (getcwd(current, sizeof current) == NULL) {
    perror("getcwd");
    exit(EXIT_FAILURE);
  }
  // Longer than the first buffer for the content of a link.
  for (size_t i = 0; i < sizeof dots - 1; ++i) {
    dots[i] = i % 2 == 0 ? '.' : '/';
  }
  dots[sizeof dots - 1] = '\0';
  (void)snprintf(directory, sizeof directory, "%s.links", path);
  (void)snprintf(target, sizeof target, "%s/%s%s/program", current, dots,
                 directory);
  (void)snprintf(debug_path, sizeof debug_path, "%s/%s.debug", directory,
                 base_name(path));
  (void)snprintf(middle, sizeof middle, "%s.middle", path);
  make_directory(directory);
  object_file_write(program, target);
  object_file_write(debug, debug_path);
  object_file_remove(middle);
  object_file_remove(path);
  check_that("create the links", symlink(target, middle) == 0 &&
                                     symlink(base_name(middle), path) == 0);
  result = path_pcinfo(path, TEXT + 4);
  check_plain_line("program through symbolic links", &result);
  object_file_remove(path);
  object_file_remove(middle);
  object_file_remove(target);
  object_file_remove(debug_path);
  (void)rmdir(directory);
}

#endif  // defined(HAVE_READLINK)

#if defined(HAVE_DL_ITERATE_PHDR) && defined(HAVE_READLINK)
// A hard link in another directory stands in for NetBSD's procfs vnode.
// Only the loader's absolute name leads to the adjacent debug file.
static void test_procfs_file(const char *path,
                             const struct object_file *debuglink) {
  struct object_file program = link_file(".gnu_debuglink", PROGBITS, debuglink);
  char current[2048];
  char directory[4200];
  char alias[4300];
  char target[4200];
  struct lookup result;

  if (getcwd(current, sizeof current) == NULL) {
    perror("getcwd");
    exit(EXIT_FAILURE);
  }
  (void)snprintf(directory, sizeof directory, "%s.proc", path);
  make_directory(directory);
  (void)snprintf(alias, sizeof alias, "%s/curproc", directory);
  make_directory(alias);
  (void)snprintf(alias, sizeof alias, "%s/curproc/file", directory);
  (void)snprintf(target, sizeof target, "%s/%s", current, path);
  object_file_set(&program, HEADER_TYPE, 3, 2);  // ET_DYN
  object_file_write(&program, target);
  object_file_remove(alias);
  check_that("create the procfs alias", link(target, alias) == 0);
  program_name = target;
  result = path_pcinfo(alias, TEXT + 4);
  check_plain_line("debug file beside the executable", &result);

  // The name is still there but now refers to a different file.
  object_file_remove(target);
  object_file_write(&program, target);
  result = path_pcinfo(alias, TEXT + 4);
  check_error("ignore a loader path for a different file", &result,
              "no debug info");
  program_name = "";
  object_file_remove(alias);
  object_file_remove(target);
  (void)snprintf(alias, sizeof alias, "%s/curproc", directory);
  (void)rmdir(alias);
  (void)rmdir(directory);
}
#endif

// PATH<suffix>, and its last component in a .gnu_debuglink section.
static void test_debuglink(const char *path) {
  const struct object_file debug = debug_file();
  struct object_file link = {.size = 0};
  struct object_file program;
  struct lookup result;
  char debug_path[4200];

  (void)snprintf(debug_path, sizeof debug_path, "%s.debug", path);
  (void)object_file_put_string(&link, base_name(debug_path));
  object_file_pad(&link, (link.size + 3) & ~(size_t)3);
  object_file_put(&link, crc32_of(&debug), 4);
  program = link_file(".gnu_debuglink", PROGBITS, &link);

  object_file_write(&debug, debug_path);
  result = object_file_pcinfo(&program, path, TEXT + 4);
  check_plain_line("debug file next to the program", &result);
#if defined(HAVE_DL_ITERATE_PHDR) && defined(HAVE_READLINK)
  test_procfs_file(path, &link);
#endif
#ifdef HAVE_READLINK
  object_file_remove(debug_path);
  test_symbolic_links(path, &program, &debug);
  object_file_write(&debug, debug_path);
#endif
  object_file_set(&link, link.size - 4, crc32_of(&debug) ^ 1, 4);
  program = link_file(".gnu_debuglink", PROGBITS, &link);
  result = object_file_pcinfo(&program, path, TEXT + 4);
  check_error("debug file with another checksum", &result, "no debug info");
#ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC
  // Without a checksum, which would refuse every damaged file.
  object_file_set(&link, link.size - 4, 0, 4);
  program = link_file(".gnu_debuglink", PROGBITS, &link);
  object_file_fail_allocations(&program, path, TEXT + 0x24, 0);
  object_file_damage_other(&debug, debug_path, &program, path, TEXT + 0x24);
#endif
  object_file_remove(debug_path);

  object_file_set(&link, link.size - 4, crc32_of(&debug), 4);
  program = link_file(".gnu_debuglink", PROGBITS, &link);
  result = object_file_pcinfo(&program, path, TEXT + 4);
  check_error("no debug file", &result, "no debug info");
  make_directory(".debug");
  (void)snprintf(debug_path, sizeof debug_path, ".debug/%s.debug",
                 base_name(path));
  object_file_write(&debug, debug_path);
  result = object_file_pcinfo(&program, path, TEXT + 4);
  check_plain_line("debug file in .debug", &result);
  {
    const struct object_file old = symbols_file();
    char old_path[4200];

    (void)snprintf(old_path, sizeof old_path, "%s.debug", path);
    object_file_write(&old, old_path);
    result = object_file_pcinfo(&program, path, TEXT + 4);
    check_plain_line("debug file in .debug behind an old one", &result);
    object_file_remove(old_path);
  }
  object_file_remove(debug_path);
}

// The name of the debug file with each number of zero bytes behind it.
static void test_debuglink_padding(const char *path) {
  const struct object_file debug = debug_file();
  char debug_path[4200];

  for (int i = 0; i < 4; ++i) {
    struct object_file link = {.size = 0};
    struct object_file program;
    struct lookup result;

    (void)snprintf(debug_path, sizeof debug_path, "%s.%.*s", path, i + 1,
                   "debug");
    object_file_write(&debug, debug_path);
    (void)object_file_put_string(&link, base_name(debug_path));
    object_file_pad(&link, (link.size + 3) & ~(size_t)3);
    object_file_put(&link, crc32_of(&debug), 4);
    program = link_file(".gnu_debuglink", PROGBITS, &link);
    result = object_file_pcinfo(&program, path, TEXT + 4);
    check_plain_line("right checksum behind the name", &result);
    object_file_set(&link, link.size - 4, crc32_of(&debug) ^ 1, 4);
    program = link_file(".gnu_debuglink", PROGBITS, &link);
    result = object_file_pcinfo(&program, path, TEXT + 4);
    check_error("wrong checksum behind the name", &result, "no debug info");
    object_file_remove(debug_path);
  }
}

static void put_build_id(struct object_file *note, unsigned char last) {
  object_file_put(note, 4, 4);
  object_file_put(note, 8, 4);
  object_file_put(note, 3, 4);  // NT_GNU_BUILD_ID
  object_file_put_text(note, "GNU", 4);
  object_file_put_text(note, "elftest", 7);
  object_file_put(note, last, 1);
}

// Names and an inlined function in the file that .gnu_debugaltlink names,
// which must have the build ID that the section has as well.
static void test_debugaltlink(const char *path) {
  static struct dwarf_unit_sections sections;
  static struct dwarf_unit_sections alternate;
  struct unit_options options = plain_unit(4, TEXT + 0x1000);
  struct object_file note = {.size = 0};
  struct object_file link = {.size = 0};
  struct object_file file;
  struct elf_file elf;
  struct lookup result;
  char alternate_path[4200];

  options.address_size = WORD;
  memset(&sections, 0, sizeof sections);
  memset(&alternate, 0, sizeof alternate);
  options.alternate_inner = add_unit(&alternate, &options);
  options.start = TEXT;
  options.alternate = &alternate;
  options.string_form = FORM_GNU_STRP_ALT;
  options.reference_form = FORM_GNU_REF_ALT;
  (void)add_unit(&sections, &options);

  put_build_id(&note, 1);
  begin_file(&elf, 0);
  add_section(&elf, ".note.gnu.build-id", NOTE, 0, 0, 0, note.data, note.size);
  add_dwarf(&elf, &alternate);
  file = end_file(&elf);
  (void)snprintf(alternate_path, sizeof alternate_path, "%s.alt", path);
  object_file_write(&file, alternate_path);
#ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC
  const struct object_file common = file;
#endif

  (void)object_file_put_string(&link, base_name(alternate_path));
  object_file_put_text(&link, "elftest", 7);
  object_file_put(&link, 1, 1);
  begin_file(&elf, 0);
  add_section(&elf, ".gnu_debugaltlink", PROGBITS, 0, 0, 0, link.data,
              link.size);
  add_dwarf(&elf, &sections);
  file = end_file(&elf);
  result = object_file_pcinfo(&file, path, TEXT + 0x24);
  check_inlined_line("names in another file", &result);
#ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC
  object_file_fail_allocations(&file, path, TEXT + 0x24, 0);
  object_file_damage(&file, path, TEXT + 0x24);
  object_file_damage_other(&common, alternate_path, &file, path, TEXT + 0x24);
#endif

  link.data[link.size - 1] = 2;
  begin_file(&elf, 0);
  add_section(&elf, ".gnu_debugaltlink", PROGBITS, 0, 0, 0, link.data,
              link.size);
  add_dwarf(&elf, &sections);
  file = end_file(&elf);
  result = object_file_pcinfo(&file, path, TEXT + 0x24);
  // Without the directory and the names, which are in the other file.
  check_frame("other file with another build ID", &result, 0, 1,
              "include/inline.h", 5, "");
  link.data[link.size - 1] = 1;
  begin_file(&elf, 0);
  add_dwarf(&elf, &alternate);
  file = end_file(&elf);
  object_file_write(&file, alternate_path);
  begin_file(&elf, 0);
  add_section(&elf, ".gnu_debugaltlink", PROGBITS, 0, 0, 0, link.data,
              link.size);
  add_dwarf(&elf, &sections);
  file = end_file(&elf);
  result = object_file_pcinfo(&file, path, TEXT + 0x24);
  check_frame("other file without a build ID", &result, 0, 1,
              "include/inline.h", 5, "");
  // A file that is its own common debug file, by a name that gets longer.
  {
    char self_name[4300];
    struct object_file self = {.size = 0};

    (void)snprintf(self_name, sizeof self_name, "./%s",
                   base_name(alternate_path));
    (void)object_file_put_string(&self, self_name);
    object_file_put_text(&self, "elftest", 7);
    object_file_put(&self, 1, 1);
    begin_file(&elf, 0);
    add_section(&elf, ".gnu_debugaltlink", PROGBITS, 0, 0, 0, self.data,
                self.size);
    add_section(&elf, ".note.gnu.build-id", NOTE, 0, 0, 0, note.data,
                note.size);
    add_dwarf(&elf, &alternate);
    file = end_file(&elf);
    object_file_write(&file, alternate_path);
    result = object_file_pcinfo(&file, path, TEXT + 0x1004);
    check_plain_line("common debug file that refers to itself", &result);
  }
  object_file_remove(alternate_path);

  link.size = 3;  // A name without its end.
  begin_file(&elf, 0);
  add_section(&elf, ".gnu_debugaltlink", PROGBITS, 0, 0, 0, link.data,
              link.size);
  add_plain_unit(&elf);
  file = end_file(&elf);
  result = object_file_pcinfo(&file, path, TEXT + 4);
  check_plain_line("name of the other file is cut off", &result);
}

// Symbols at the same address and inside each other.
static void test_nested_symbols(const char *path) {
  static const struct {
    const char *name;
    uint32_t offset;
    uint32_t size;
  } functions[] = {
      {"alias1", 0, 0},    {"outer", 0, 0x80},  {"alias2", 0, 0},
      {"alias3", 0, 0},    {"inner1", 0x10, 8}, {"inner2", 0x20, 8},
      {"inner3", 0x30, 8}, {"label", 0x30, 0},  {"other", 0x90, 0x10}};
  static const struct {
    const char *name;
    uint32_t offset;
    uint32_t start;
  } lookups[] = {{"outer", 0, 0},        {"outer", 8, 0},
                 {"inner1", 0x14, 0x10}, {"outer", 0x18, 0},
                 {"inner3", 0x30, 0x30}, {"outer", 0x7f, 0},
                 {NULL, 0x80, 0},        {"other", 0x90, 0x90}};
  struct object_file symbols = {.size = 0};
  struct object_file names = {.size = 0};
  struct object_file file;
  struct elf_file elf;

  (void)object_file_put_string(&names, "");
  for (size_t i = 0; i < sizeof functions / sizeof functions[0]; ++i) {
    put_symbol(&symbols, object_file_put_string(&names, functions[i].name),
               TEXT + functions[i].offset, functions[i].size, 2, 1);
  }
  begin_file(&elf, 0);
  add_section(&elf, ".symtab", SYMTAB, 0, 0, (uint32_t)elf.count + 1,
              symbols.data, symbols.size);
  add_section(&elf, ".strtab", STRTAB, 0, 0, 0, names.data, names.size);
  file = end_file(&elf);
  for (size_t i = 0; i < sizeof lookups / sizeof lookups[0]; ++i) {
    const struct lookup result =
        object_file_syminfo(&file, path, TEXT + lookups[i].offset);
    check_symbol("nested symbols", &result, lookups[i].name,
                 lookups[i].name == NULL ? 0 : TEXT + lookups[i].start);
  }
}

// Add .gnu_debugdata with SYMBOLS as an xz file with one stored chunk, or
// with nothing in it.
static void add_minidebug(struct elf_file *elf,
                          const struct object_file *symbols) {
  struct object_file xz = {.swap = LIBSTACKTRAIL_IS(ORDER_BIG)};
  struct object_file index = {.swap = LIBSTACKTRAIL_IS(ORDER_BIG)};
  struct object_file part = {.swap = LIBSTACKTRAIL_IS(ORDER_BIG)};
  // Of the block without its padding: header, chunk, end marker.
  const size_t unpadded = symbols == NULL ? 0 : 12 + 3 + symbols->size + 1;

  object_file_put_text(&xz,
                       "\375"
                       "7zXZ",
                       6);
  object_file_put(&part, 0, 2);  // No checksum of the data.
  object_file_put_bytes(&xz, part.data, part.size);
  object_file_put(&xz, crc32_of(&part), 4);
  if (symbols == NULL) {
    object_file_pad(&index, 4);
  } else {
    // The block header: LZMA2 with a dictionary of 4 KiB.
    static const unsigned char header[] = {2, 0, 0x21, 1, 0, 0, 0, 0};

    memcpy(part.data, header, sizeof header);
    part.size = sizeof header;
    object_file_put_bytes(&xz, part.data, part.size);
    object_file_put(&xz, crc32_of(&part), 4);
    object_file_put(&xz, 1, 1);
    object_file_put(&xz, (symbols->size - 1) >> 8, 1);
    object_file_put(&xz, (symbols->size - 1) & 0xff, 1);
    object_file_put_bytes(&xz, symbols->data, symbols->size);
    object_file_put(&xz, 0, 1);
    object_file_pad(&xz, (xz.size + 3) & ~(size_t)3);
    object_file_put(&index, 0, 1);
    object_file_put(&index, 1, 1);
    object_file_put(&index, 0x80 | (unpadded & 0x7f), 1);
    object_file_put(&index, unpadded >> 7, 1);
    object_file_put(&index, 0x80 | (symbols->size & 0x7f), 1);
    object_file_put(&index, symbols->size >> 7, 1);
    object_file_pad(&index, 8);
  }
  object_file_put_bytes(&xz, index.data, index.size);
  object_file_put(&xz, crc32_of(&index), 4);
  part.size = 0;
  object_file_put(&part, index.size / 4, 4);
  object_file_put(&part, 0, 2);
  object_file_put(&xz, crc32_of(&part), 4);
  object_file_put_bytes(&xz, part.data, part.size);
  object_file_put_text(&xz, "YZ", 2);
  add_section(elf, ".gnu_debugdata", PROGBITS, 0, 0, 0, xz.data, xz.size);
}

// The symbols in .gnu_debugdata are in addition to what the file has.
static void test_minidebug(const char *path) {
  const struct object_file symbols = symbols_file();
  struct object_file program;
  struct elf_file elf;
  struct lookup result;

  begin_file(&elf, 0);
  add_minidebug(&elf, &symbols);
  program = end_file(&elf);
  check_second("symbols in .gnu_debugdata", &program, path);
#ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC
  object_file_fail_allocations(&program, path, TEXT + 0x18, 1);
  object_file_damage(&program, path, TEXT + 0x18);
#endif

  begin_file(&elf, 0);
  add_minidebug(&elf, &symbols);
  add_plain_unit(&elf);
  program = end_file(&elf);
  check_second("symbols in .gnu_debugdata, with DWARF", &program, path);
  result = object_file_pcinfo(&program, path, TEXT + 4);
  check_plain_line("DWARF next to .gnu_debugdata", &result);

  begin_file(&elf, 0);
  add_minidebug(&elf, NULL);
  add_symbols(&elf, SYMTAB, TEXT);
  add_plain_unit(&elf);
  program = end_file(&elf);
  check_second("symbols next to an empty .gnu_debugdata", &program, path);
  result = object_file_pcinfo(&program, path, TEXT + 4);
  check_plain_line("DWARF next to an empty .gnu_debugdata", &result);
}

#ifdef LIBSTACKTRAIL_TEST_BUILD_ID_DIR

static void test_build_id(const char *path) {
  static const char hex[] = "6c667465737405";  // "elftest" and 5, without "e".
  const struct object_file debug = debug_file();
  struct object_file note = {.size = 0};
  struct object_file program;
  struct lookup result;
  char directory[4200];
  char debug_path[4400];

  put_build_id(&note, 5);
  program = link_file(".note.gnu.build-id", NOTE, &note);
  make_directory(LIBSTACKTRAIL_TEST_BUILD_ID_DIR);
  (void)snprintf(directory, sizeof directory, "%s/%02x",
                 LIBSTACKTRAIL_TEST_BUILD_ID_DIR, 'e');
  make_directory(directory);
  (void)snprintf(debug_path, sizeof debug_path, "%s/%s.debug", directory, hex);
  object_file_write(&debug, debug_path);
  result = object_file_pcinfo(&program, path, TEXT + 4);
  check_plain_line("debug file with the build ID", &result);
#  ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC
  object_file_fail_allocations(&program, path, TEXT + 0x24, 0);
#  endif
  object_file_remove(debug_path);
  result = object_file_pcinfo(&program, path, TEXT + 4);
  check_error("no debug file with the build ID", &result, "no debug info");
}

#endif  // defined(LIBSTACKTRAIL_TEST_BUILD_ID_DIR)

#ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC

// Two units, of which the second covers a part of the first. A byte of SECTION
// at OFFSET is wrong, unless SECTION is DEBUG_MAX.  Before version 5, the line
// program defines a file.
static struct object_file two_units_file(int version,
                                         enum dwarf_section section,
                                         size_t offset) {
  static struct dwarf_unit_sections sections;
  struct unit_options options = plain_unit(version, TEXT);
  struct elf_file elf;

  memset(&sections, 0, sizeof sections);
  options.address_size = WORD;
  options.with_defined_file = version < 5;
  (void)add_unit(&sections, &options);
  options.start = TEXT + 0x60;
  options.size = 0x10;
  (void)add_unit(&sections, &options);
  if (section != DEBUG_MAX) {
    object_file_set(&sections.data[section], offset, 0x7f, 1);
  }
  begin_file(&elf, 0);
  add_dwarf(&elf, &sections);
  return end_file(&elf);
}

// What is read before an error must not stay in memory.
static void test_kept_blocks(const char *path, int flags, int version) {
  static struct dwarf_unit_sections sections;
  struct unit_options options = plain_unit(version, TEXT);
  struct object_file file;
  size_t first_function;
  size_t unit_end;
  uint64_t units;
  uint64_t lines;
  uint64_t kept;
  uint64_t allowed[6];

  memset(&sections, 0, sizeof sections);
  options.address_size = WORD;
  options.with_defined_file = version < 5;
  first_function = (size_t)add_unit(&sections, &options);
  unit_end = sections.data[DEBUG_INFO].size - 1;

  // The version of the line table; the first function; the end of the unit.
  file = two_units_file(version, DEBUG_LINE, 4);
  units = object_file_kept_blocks(&file, path, TEXT + 0x24);
  file = two_units_file(version, DEBUG_INFO, first_function);
  lines = object_file_kept_blocks(&file, path, TEXT + 0x24);
  // Without threads, the next unit uses the memory for the functions again.
  lines += (flags & 1) != 0 ? 0 : 1;
  file = two_units_file(version, DEBUG_INFO, unit_end);
  kept = object_file_kept_blocks(&file, path, TEXT + 0x24);
  check_that("no function is kept of a unit with an error",
             units > 1 && lines > units && kept == lines);

  // Without threads, the memory for functions can stay for the next unit, or is
  // not there yet.
  allowed[0] = units;
  allowed[1] = lines;
  allowed[2] = (flags & 1) != 0 ? lines : lines - 1;
  // The first or the second unit is left out.
  file = two_units_file(version, DEBUG_INFO, 4);
  allowed[3] = object_file_kept_blocks(&file, path, TEXT + 0x24);
  file = two_units_file(version, DEBUG_INFO, unit_end + 1 + 4);
  allowed[4] = object_file_kept_blocks(&file, path, TEXT + 0x24);
  file = two_units_file(version, DEBUG_MAX, 0);
  // The test program is not recorded as a module.
  allowed[5] = object_file_kept_blocks(&file, path, TEXT + 0x24) - 1;
  check_that("failing allocations keep nothing that is not used",
             object_file_keeps_only(&file, path, TEXT + 0x24, allowed,
                                    sizeof allowed / sizeof allowed[0]));
}

static void test_damage(const char *path) {
  const struct object_file symbols = symbols_file();
  const struct object_file debug = debug_file();
  struct object_file link = {.size = 0};
  struct object_file program;

  object_file_fail_allocations(&symbols, path, TEXT + 0x18, 1);
  object_file_fail_allocations(&debug, path, TEXT + 0x24, 0);
  object_file_damage(&symbols, path, TEXT + 0x18);
  object_file_damage(&debug, path, TEXT + 0x24);
  (void)object_file_put_string(&link, "missing");
  object_file_put(&link, 1, 4);
  program = link_file(".gnu_debuglink", PROGBITS, &link);
  object_file_damage(&program, path, TEXT);
  program = link_file(".gnu_debugaltlink", PROGBITS, &link);
  object_file_damage(&program, path, TEXT);
  link.size = 0;
  put_build_id(&link, 9);
  program = link_file(".note.gnu.build-id", NOTE, &link);
  object_file_damage(&program, path, TEXT);
}

#endif  // defined(LIBSTACKTRAIL_TEST_FAILING_ALLOC)

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: the reader of ELF files on small executables that the
  //   test writes: symbols, DWARF sections, also compressed, extended section
  //   numbers, function descriptors, debug files found by .gnu_debuglink,
  //   .gnu_debugaltlink and build ID, .gnu_debugdata, a program with a loaded
  //   module, a program that the system lists by a name, a single file
  //   without the loaded modules, debug sections that are more than 512 MiB
  //   apart, and files with one
  //   wrong field. The variants "alloc" cut the files off or change them at
  //   each byte, also those that a program leads to, and make each allocation
  //   fail in turn. They also count the blocks of memory that an error leaves.
  // Success criteria: an address inside a function gives its name, start and
  //   size, also if other symbols are at the same address or inside it, or its
  //   file and line; a debug file with another checksum or build ID does not
  //   count; each wrong field gives one error that names it; a damaged debug
  //   file and unusable DWARF do not hide the symbols of the program. A
  //   procfs alias still finds adjacent debug data for the same file. A
  //   PIE without a load address reports an error and closes the file. A
  //   damaged file ends without a crash; what was read before an error does
  //   not stay in memory.
  // Why it matters: linkers do not produce these files on request, and a
  //   program with a damaged file must not crash when it reports an error.
  char path[1024];

  object_file_path(path, sizeof path, argv[0]);
  for (int flags = 0; flags <= FILE_FLAGS_MAX; ++flags) {
    object_file_set_flags(flags);
    test_symbols(path);
    test_lines(path);
    check_unusable_dwarf(path);
    test_compressed(path);
    test_unusable_compression(path);
#if !LIBSTACKTRAIL_IS(DOS_PATHS)
    test_distant_sections(path);
#endif
  }
  for (int flags = 0; flags <= TEST_FLAGS_MAX; ++flags) {
    test_file_only(path, flags);
    object_file_set_flags(flags);
#ifdef HAVE_DL_ITERATE_PHDR
    test_module(path);
    test_module_of_unusable_program(path);
    test_program_with_name(path);
#endif
  }
  object_file_set_flags(0);
#ifdef HAVE_DL_ITERATE_PHDR
  test_missing_program(path);
#endif
  test_late_thread(path);
  test_nested_symbols(path);
  test_errors(path);
  test_extended_numbers(path);
  test_function_descriptors(path);
  test_debuglink(path);
  test_debuglink_padding(path);
  test_damaged_debug_file(path);
  test_debug_file_without_dwarf(path);
  test_debugaltlink(path);
  test_minidebug(path);
#ifdef LIBSTACKTRAIL_TEST_BUILD_ID_DIR
  test_build_id(path);
#endif
#ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC
  test_damage(path);
  for (int flags = 0; flags <= FILE_FLAGS_MAX; ++flags) {
    object_file_set_flags(flags);
    test_kept_blocks(path, flags, 5);
    test_kept_blocks(path, flags, 4);
  }
  object_file_set_flags(0);
  for (int is_gnu = 0; is_gnu <= 1; ++is_gnu) {
    struct object_file file = compressed_file(is_gnu, 5);

    object_file_fail_allocations(&file, path, TEXT + 0x24, 0);
    object_file_damage(&file, path, TEXT + 0x24);
    file = compressed_file(is_gnu, 99);
    check_that("nothing is kept of compressed DWARF that cannot be used",
               object_file_kept_blocks(&file, path, TEXT) == 1);
  }
#endif
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
