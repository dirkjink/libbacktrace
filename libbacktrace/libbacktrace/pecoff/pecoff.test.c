// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libbacktrace/private/config.h>
#include <libbacktrace/testing/object_file.h>
#include <libbacktrace/testing/testlib.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef HAVE_WINDOWS_H

// The library takes the addresses from the loaded modules, not from the
// given file.

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: the symbol table of the running program at the address
  //   where Windows has loaded it.
  // Success criteria: the address of main() has the name "main".
  // Why it matters: the names of functions without debug information come
  //   from here, and with ASLR the address differs from the one in the file.
  const uintptr_t address = (uintptr_t)&main;
  const struct lookup result = program_syminfo(argv[0], address);

  check_symbol("main", &result, "main", address);
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

#else  // !defined(HAVE_WINDOWS_H)

enum { IMAGE_BASE = 0x400000, SECTION = 0x1000 };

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
  const uint32_t header = 0x80;
  const uint32_t optional_size = is_64 ? 240 : 224;
  const uint32_t optional = header + 4 + 20;
  const uint32_t symbols = optional + optional_size + 40;
  struct object_file file = {.size = 0};

  object_file_put_text(&file, "MZ", 0x3c);
  object_file_put(&file, header, 4);
  object_file_pad(&file, header);
  object_file_put_text(&file, "PE", 4);

  object_file_put(&file, is_64 ? 0x8664 : 0x14c, 2);  // machine
  object_file_put(&file, 1, 2);                       // sections
  object_file_put(&file, 0, 4);                       // time stamp
  object_file_put(&file, symbols, 4);
  object_file_put(&file, 3, 4);  // number of symbols
  object_file_put(&file, optional_size, 2);
  object_file_put(&file, 0, 2);  // characteristics

  object_file_put(&file, is_64 ? 0x20b : 0x10b, 2);  // magic: PE32+ or PE32
  object_file_pad(&file, optional + (is_64 ? 24 : 28));
  object_file_put(&file, IMAGE_BASE, is_64 ? 8 : 4);
  object_file_pad(&file, optional + optional_size);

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

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: the reader of PE/COFF files on small executables, PE32
  //   and PE32+, that the test writes, and on a file in another format.
  // Success criteria: an address inside a function gives its name and its
  //   start, image base and section included; a leading underscore is
  //   removed in PE32 only; a variable does not count; a file without debug
  //   information and a foreign file each give one error that says so.
  // Why it matters: it shows on every system that the directory pecoff/ was
  //   built in and works; the other tests of the reader need Windows.
  const uintptr_t start = IMAGE_BASE + SECTION;
  struct object_file file;
  struct lookup result;
  char path[4096];

  (void)snprintf(path, sizeof path, "%s.input", argv[0]);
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
    result = object_file_pcinfo(&file, path, start + 0x10);
    check_error("no debug information", &result, "no debug info in PE/COFF");
  }

  file.size = 0;
  object_file_put_text(&file, "\177ELF", 256);
  result = object_file_syminfo(&file, path, start);
  check_error("foreign file", &result, "not COFF");

  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

#endif  // !defined(HAVE_WINDOWS_H)
