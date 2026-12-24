// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libbacktrace/private/config.h>
#include <libbacktrace/testing/object_file.h>
#include <libbacktrace/testing/testlib.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef HAVE_MACH_O_DYLD_H

// The library reads the images that dyld has loaded, not the given file.

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: the symbol table of the running program, found through
  //   dyld.
  // Success criteria: the address of main() has the name "main", without
  //   the underscore of the file.
  // Why it matters: the names of functions without debug information come
  //   from here.
  const uintptr_t address = (uintptr_t)&main;
  const struct lookup result = program_syminfo(argv[0], address);

  check_symbol("main", &result, "main", address);
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

#else  // !defined(HAVE_MACH_O_DYLD_H)

enum { ADDRESS = 0x4000 };

// An executable with the symbols "_first" at ADDRESS, "_second" 0x20 bytes
// later and an undefined one in between. "_end" follows because the reader
// does not report the last symbol: nothing says where it ends.
static struct object_file macho_file(int is_64) {
  static const struct {
    uint32_t name;
    uint32_t type;
    uint32_t offset;
  } symbols[] = {
      {1, 0x0e, 0}, {8, 0x01, 0x10}, {19, 0x0e, 0x20}, {27, 0x0e, 0x30}};
  const size_t count = sizeof symbols / sizeof symbols[0];
  const size_t header_size = is_64 ? 32 : 28;
  const size_t symbol_size = is_64 ? 16 : 12;
  const size_t command_size = 24;
  const size_t symbols_offset = header_size + command_size;
  struct object_file file = {.size = 0};

  object_file_put(&file, is_64 ? 0xfeedfacf : 0xfeedface, 4);
  object_file_put(&file, 0, 4);  // cputype
  object_file_put(&file, 0, 4);  // cpusubtype
  object_file_put(&file, 2, 4);  // filetype: MH_EXECUTE
  object_file_put(&file, 1, 4);  // ncmds
  object_file_put(&file, command_size, 4);
  object_file_pad(&file, header_size);

  object_file_put(&file, 2, 4);  // cmd: LC_SYMTAB
  object_file_put(&file, command_size, 4);
  object_file_put(&file, symbols_offset, 4);
  object_file_put(&file, count, 4);
  object_file_put(&file, symbols_offset + (count * symbol_size), 4);
  object_file_put(&file, 32, 4);  // strsize

  for (size_t i = 0; i < count; ++i) {
    object_file_put(&file, symbols[i].name, 4);
    object_file_put(&file, symbols[i].type, 1);
    object_file_put(&file, 1, 1);  // n_sect
    object_file_put(&file, 0, 2);  // n_desc
    object_file_put(&file, ADDRESS + symbols[i].offset, is_64 ? 8 : 4);
  }

  object_file_put_text(&file, "", 1);
  object_file_put_text(&file, "_first", 7);
  object_file_put_text(&file, "_undefined", 11);
  object_file_put_text(&file, "_second", 8);
  object_file_put_text(&file, "_end", 5);
  return file;
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: the reader of Mach-O files on small executables, 32-bit
  //   and 64-bit, that the test writes, and on a file in another format.
  // Success criteria: an address inside a function gives its name without
  //   the underscore and its start; an undefined symbol does not count; a
  //   file without debug information and a foreign file each give one error
  //   that says so.
  // Why it matters: it shows on every system that the directory macho/ was
  //   built in and works; the other tests of the reader need macOS.
  struct object_file file;
  struct lookup result;
  char path[4096];

  (void)snprintf(path, sizeof path, "%s.input", argv[0]);
  for (int is_64 = 0; is_64 <= 1; ++is_64) {
    file = macho_file(is_64);
    result = object_file_syminfo(&file, path, ADDRESS + 0x18);
    check_symbol("inside the first function", &result, "first", ADDRESS);
    result = object_file_syminfo(&file, path, ADDRESS + 0x20);
    check_symbol("start of the second function", &result, "second",
                 ADDRESS + 0x20);
    result = object_file_syminfo(&file, path, ADDRESS - 1);
    check_symbol("before the first function", &result, NULL, 0);
    result = object_file_pcinfo(&file, path, ADDRESS);
    check_error("no debug information", &result, "no debug info in Mach-O");
  }

  file.size = 0;
  object_file_put_text(&file, "\177ELF", 256);
  result = object_file_syminfo(&file, path, ADDRESS);
  check_error("foreign file", &result, "not in Mach-O format");

  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

#endif  // !defined(HAVE_MACH_O_DYLD_H)
