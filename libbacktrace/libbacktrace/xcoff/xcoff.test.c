// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libbacktrace/private/config.h>
#include <libbacktrace/testing/object_file.h>
#include <libbacktrace/testing/testlib.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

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

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: the reader of XCOFF files on a small executable that the
  //   test writes, and on a file in another format.
  // Success criteria: an address inside a function gives its name without
  //   the period of the file, its start and size; an address behind its end and
  //   a variable give no name; a file without debug information and a foreign
  //   file each give one error that says so.
  // Why it matters: it shows on every system that the directory xcoff/ was
  //   built in and works; no CI job runs AIX.
  const uintptr_t text = (uintptr_t)(TEXT_BASE + TEXT_OFFSET);
  struct object_file file = xcoff_file();
  struct lookup result;
  char path[4096];

  (void)snprintf(path, sizeof path, "%s.input", argv[0]);
  result = object_file_syminfo(&file, path, text + 0x18);
  check_symbol("inside the first function", &result, "first", text + 0x10);
  if (result.size != 0x20) {
    fprintf(stderr, "size %#llx, expected 0x20\n",
            (unsigned long long)result.size);
    ++failures;
  }
  result = object_file_syminfo(&file, path, text + 0x40);
  check_symbol("start of the second function", &result, "second", text + 0x40);
  result = object_file_syminfo(&file, path, text + 0x34);
  check_symbol("between the functions", &result, NULL, 0);
  result = object_file_pcinfo(&file, path, text + 0x10);
  check_error("no debug information", &result, "no debug info in XCOFF");

  file.size = 0;
  object_file_put_text(&file, "\177ELF", 256);
  result = object_file_syminfo(&file, path, text);
  check_error("foreign file", &result, "not XCOFF");

  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
