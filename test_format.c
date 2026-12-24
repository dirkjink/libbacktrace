/* test_format.c -- Test for libbacktrace library
   Copyright (C) 2018-2026 Free Software Foundation, Inc.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are
met:

    (1) Redistributions of source code must retain the above copyright
    notice, this list of conditions and the following disclaimer.

    (2) Redistributions in binary form must reproduce the above copyright
    notice, this list of conditions and the following disclaimer in
    the documentation and/or other materials provided with the
    distribution.

    (3) The name of the author may not be used to
    endorse or promote products derived from this software without
    specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT,
INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
POSSIBILITY OF SUCH DAMAGE.  */

/* This program tests the externally visible interfaces of the
   libbacktrace library.  It is built once for the reader of each file
   format.  It writes small files in that format, intact and damaged ones,
   and looks up an address in them.  TEST_ELF, TEST_MACHO, TEST_PECOFF or
   TEST_XCOFF selects the format; the value of TEST_ELF and TEST_XCOFF is
   the size of an address in bits.  */

#include "config.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "filenames.h"

#include "backtrace.h"
#include "backtrace-supported.h"

#include "testlib.h"

/* On macOS and Windows the readers of the native format look at the modules
   of the running program and not at the file.  */

#if defined (TEST_ELF) || defined (TEST_XCOFF) \
    || (defined (TEST_MACHO) && !defined (HAVE_MACH_O_DYLD_H)) \
    || (defined (TEST_PECOFF) && !defined (HAVE_WINDOWS_H))
#define TEST_FILES 1
#endif

#ifdef TEST_FILES

/* A file in memory.  */

struct image
{
  unsigned char data[4096];
  size_t size;
};

/* What a lookup reported.  */

struct lookup
{
  int errors;
  char message[200];
  char function[100];
  char filename[100];
  int lineno;
};

/* The name of the file that the test writes.  */

static char image_name[200];

/* Append zeros until IMAGE has SIZE bytes.  */

static void
pad (struct image *image, size_t size)
{
  assert (size >= image->size && size <= sizeof image->data);
  memset (image->data + image->size, 0, size - image->size);
  image->size = size;
}

/* Store the lower WIDTH bytes of VALUE at OFFSET, in the byte order of the
   host.  */

static void
set (struct image *image, size_t offset, uint64_t value, size_t width)
{
  uint16_t v2 = (uint16_t) value;
  uint32_t v4 = (uint32_t) value;

  assert (offset + width <= image->size);
  switch (width)
    {
    case 1:
      image->data[offset] = (unsigned char) value;
      break;
    case 2:
      memcpy (image->data + offset, &v2, 2);
      break;
    case 4:
      memcpy (image->data + offset, &v4, 4);
      break;
    case 8:
      memcpy (image->data + offset, &value, 8);
      break;
    default:
      abort ();
    }
}

/* Append a number.  */

static void
put (struct image *image, uint64_t value, size_t width)
{
  pad (image, image->size + width);
  set (image, image->size - width, value, width);
}

/* Append SIZE bytes.  */

static void
put_bytes (struct image *image, const void *bytes, size_t size)
{
  pad (image, image->size + size);
  memcpy (image->data + image->size - size, bytes, size);
}

/* Append a string and zeros, together SIZE bytes.  */

static void
put_text (struct image *image, const char *text, size_t size)
{
  size_t length = strlen (text);

  assert (length <= size);
  put_bytes (image, text, length);
  pad (image, image->size + size - length);
}

static void
write_image (const struct image *image, const char *name)
{
  FILE *f;

  f = fopen (name, "wb");
  if (f == NULL
      || fwrite (image->data, 1, image->size, f) != image->size
      || fclose (f) != 0)
    {
      perror (name);
      exit (EXIT_FAILURE);
    }
}

static void
copy_string (char *to, size_t size, const char *from)
{
  if (from == NULL)
    from = "(null)";
  strncpy (to, from, size - 1);
  to[size - 1] = '\0';
}

/* Keep the first error.  */

static void
lookup_error (void *vdata, const char *msg, int errnum ATTRIBUTE_UNUSED)
{
  struct lookup *result = (struct lookup *) vdata;

  if (result->errors == 0)
    copy_string (result->message, sizeof result->message, msg);
  ++result->errors;
}

static void
lookup_symbol (void *vdata, uintptr_t pc ATTRIBUTE_UNUSED,
	       const char *symname, uintptr_t symval ATTRIBUTE_UNUSED,
	       uintptr_t symsize ATTRIBUTE_UNUSED)
{
  struct lookup *result = (struct lookup *) vdata;

  copy_string (result->function, sizeof result->function, symname);
}

static int
lookup_line (void *vdata, uintptr_t pc ATTRIBUTE_UNUSED, const char *filename,
	     int lineno, const char *function)
{
  struct lookup *result = (struct lookup *) vdata;

  copy_string (result->filename, sizeof result->filename, filename);
  copy_string (result->function, sizeof result->function, function);
  result->lineno = lineno;
  return 0;
}

/* Look up PC in IMAGE: the symbol, or if LINE, the file and line.  */

static struct lookup
look_up (const struct image *image, uint64_t pc, int line)
{
  struct backtrace_state *image_state;
  struct lookup result;

  memset (&result, 0, sizeof result);
  write_image (image, image_name);
  image_state = backtrace_create_state (image_name, 0, lookup_error, &result);
  if (image_state == NULL)
    abort ();
  if (line)
    backtrace_pcinfo (image_state, (uintptr_t) pc, lookup_line, lookup_error,
		      &result);
  else
    backtrace_syminfo (image_state, (uintptr_t) pc, lookup_symbol,
		       lookup_error, &result);
  remove (image_name);
  return result;
}

/* Expect the symbol FUNCTION at PC.  */

static void
expect_symbol (const char *test, const struct image *image, uint64_t pc,
	       const char *function)
{
  struct lookup result = look_up (image, pc, 0);

  if (result.errors != 0 || strcmp (result.function, function) != 0)
    {
      fprintf (stderr, "%s: got symbol \"%s\" and error \"%s\", want \"%s\"\n",
	       test, result.function, result.message, function);
      ++failures;
    }
}

/* Expect an error that contains MESSAGE.  */

static void
expect_error (const char *test, const struct image *image, uint64_t pc,
	      int line, const char *message)
{
  struct lookup result = look_up (image, pc, line);

  if (result.errors == 0 || strstr (result.message, message) == NULL)
    {
      fprintf (stderr, "%s: got symbol \"%s\" and error \"%s\", "
	       "want error \"%s\"\n",
	       test, result.function, result.message, message);
      ++failures;
    }
}

#endif /* defined (TEST_FILES) */

#ifdef TEST_ELF

#if TEST_ELF == 64
#define WORD 8
#define EHDR_SIZE 64
#define SHDR_SIZE 64
#else
#define WORD 4
#define EHDR_SIZE 52
#define SHDR_SIZE 40
#endif

/* Offsets in the ELF header and in a section header.  */
#define E_SHOFF (24 + 2 * WORD)
#define E_SHNUM (EHDR_SIZE - 4)
#define SH_OFFSET (8 + 2 * WORD)
#define SH_SIZE (8 + 3 * WORD)

#define TEXT 0x10000

/* The library calls this function and not the one of the C library, so that
   it reads the files of the test only, and not the test program itself.  */

struct dl_phdr_info;
extern int dl_iterate_phdr (int (*) (struct dl_phdr_info *, size_t, void *),
			    void *);

int
dl_iterate_phdr (int (*callback) (struct dl_phdr_info *, size_t, void *)
		 ATTRIBUTE_UNUSED,
		 void *data ATTRIBUTE_UNUSED)
{
  return 0;
}

struct elf_builder
{
  struct image file;
  struct image names;
  struct image headers;
  unsigned int count;
};

/* Add a section with CONTENT.  */

static void
elf_section (struct elf_builder *elf, const char *name, uint32_t type,
	     uint64_t addr, uint32_t link, const struct image *content)
{
  /* Align the symbol table.  */
  if (type == 2)
    pad (&elf->file, (elf->file.size + 7) & ~(size_t) 7);
  put (&elf->headers, elf->names.size, 4);
  put (&elf->headers, type, 4);
  put (&elf->headers, type == 1 ? 2 : 0, WORD);	/* SHF_ALLOC */
  put (&elf->headers, addr, WORD);
  put (&elf->headers, elf->file.size, WORD);
  put (&elf->headers, content->size, WORD);
  put (&elf->headers, link, 4);
  put (&elf->headers, 0, 4);
  put (&elf->headers, 1, WORD);
  put (&elf->headers, 0, WORD);
  put_text (&elf->names, name, strlen (name) + 1);
  put_bytes (&elf->file, content->data, content->size);
  ++elf->count;
}

/* Start a file.  Section 1 is .text at the address TEXT.  */

static void
elf_begin (struct elf_builder *elf, unsigned int machine)
{
  static const struct image empty;
  uint16_t one = 1;

  memset (elf, 0, sizeof *elf);
  put_text (&elf->file, "\177ELF", 4);
  put (&elf->file, WORD / 4, 1);
  put (&elf->file, *(unsigned char *) &one == 1 ? 1 : 2, 1);
  put (&elf->file, 1, 1);
  pad (&elf->file, 16);
  put (&elf->file, 2, 2);	/* ET_EXEC */
  put (&elf->file, machine, 2);
  put (&elf->file, 1, 4);
  pad (&elf->file, EHDR_SIZE);
  pad (&elf->headers, SHDR_SIZE);
  pad (&elf->names, 1);
  elf->count = 1;
  elf_section (elf, ".text", 1, TEXT, 0, &empty);
}

/* Add the section names and the section headers.  */

static void
elf_end (struct elf_builder *elf)
{
  struct image names;

  names = elf->names;
  put_text (&names, ".shstrtab", 10);
  elf_section (elf, ".shstrtab", 3, 0, 0, &names);
  pad (&elf->file, (elf->file.size + 7) & ~(size_t) 7);
  set (&elf->file, E_SHOFF, elf->file.size, WORD);
  set (&elf->file, E_SHNUM, elf->count, 2);
  set (&elf->file, E_SHNUM + 2, elf->count - 1, 2);
  put_bytes (&elf->file, elf->headers.data, elf->headers.size);
}

/* The offset of the header of section INDEX in the file.  */

static size_t
elf_header (const struct elf_builder *elf, unsigned int index)
{
  return elf->file.size - (elf->count - index) * SHDR_SIZE;
}

static void
elf_symbol (struct image *symbols, unsigned int name, uint64_t value)
{
  put (symbols, name, 4);
#if TEST_ELF == 32
  put (symbols, value, 4);
  put (symbols, 0x20, 4);
#endif
  put (symbols, name == 0 ? 0 : 2, 1);	/* STT_FUNC */
  put (symbols, 0, 1);
  put (symbols, name == 0 ? 0 : 1, 2);
#if TEST_ELF == 64
  put (symbols, value, 8);
  put (symbols, 0x20, 8);
#endif
}

/* Add the functions "first" at BASE + 0x10 and "second" at BASE + 0x40, both
   of 0x20 bytes, as the sections 2 and 3.  */

static void
elf_symbols (struct elf_builder *elf, uint64_t base)
{
  struct image symbols;
  struct image names;

  memset (&symbols, 0, sizeof symbols);
  memset (&names, 0, sizeof names);
  elf_symbol (&symbols, 0, 0);
  elf_symbol (&symbols, 1, base + 0x10);
  elf_symbol (&symbols, 7, base + 0x40);
  pad (&names, 1);
  put_text (&names, "first", 6);
  put_text (&names, "second", 7);
  elf_section (elf, ".symtab", 2, 0, 3, &symbols);
  elf_section (elf, ".strtab", 3, 0, 0, &names);
}

/* A file with symbols.  Section 4 has the section names.  */

static void
elf_symbol_file (struct elf_builder *elf)
{
  elf_begin (elf, 0);
  elf_symbols (elf, TEXT);
  elf_end (elf);
}

static uint32_t
image_crc32 (const struct image *image)
{
  uint32_t crc;
  size_t i;
  int bit;

  crc = 0xffffffff;
  for (i = 0; i < image->size; ++i)
    {
      crc ^= image->data[i];
      for (bit = 0; bit < 8; ++bit)
	crc = (crc >> 1) ^ ((crc & 1) != 0 ? 0xedb88320 : 0);
    }
  return ~crc;
}

/* The file has no symbols and refers to another one that has them.  Its
   checksum must be verified for every length of the name.  */

static void
test_debuglink (void)
{
  static struct elf_builder debug;
  static struct elf_builder elf;
  struct image link;
  char name[sizeof image_name + 8];
  int i;

  elf_symbol_file (&debug);
  for (i = 1; i <= 4; ++i)
    {
      snprintf (name, sizeof name, "%s.%.*s", image_name, i, "dddd");
      write_image (&debug.file, name);
      memset (&link, 0, sizeof link);
      put_text (&link, name, strlen (name) + 1);
      pad (&link, (link.size + 3) & ~(size_t) 3);
      put (&link, image_crc32 (&debug.file), 4);
      elf_begin (&elf, 0);
      elf_section (&elf, ".gnu_debuglink", 1, 0, 0, &link);
      elf_end (&elf);
      expect_symbol ("debug file", &elf.file, TEXT + 0x18, "first");

      set (&link, link.size - 4, image_crc32 (&debug.file) ^ 1, 4);
      elf_begin (&elf, 0);
      elf_section (&elf, ".gnu_debuglink", 1, 0, 0, &link);
      elf_end (&elf);
      expect_error ("debug file with another checksum", &elf.file,
		    TEXT + 0x18, 0, "no symbol table");
      remove (name);
    }
}

/* String tables that have no zero byte at the end.  */

static void
test_unterminated_names (void)
{
  static struct elf_builder elf;

  elf_symbol_file (&elf);
  set (&elf.file, elf_header (&elf, 4) + SH_SIZE, elf.names.size - 1, WORD);
  expect_error ("section names without an end", &elf.file, TEXT + 0x18, 0,
		"section names are not terminated");
  elf_symbol_file (&elf);
  set (&elf.file, elf_header (&elf, 3) + SH_SIZE, 13, WORD);
  expect_error ("symbol names without an end", &elf.file, TEXT + 0x18, 0,
		"symbol names are not terminated");
}

/* On PowerPC64 with the old ABI, the value of a symbol is the address of a
   descriptor in .opd, which starts with the address of the code.  */

static void
test_function_descriptors (void)
{
  static struct elf_builder elf;
  struct image opd;

  memset (&opd, 0, sizeof opd);
  pad (&opd, 0x10);
  put (&opd, TEXT + 0x810, WORD);
  pad (&opd, 0x40);
  put (&opd, TEXT + 0x840, WORD);
  elf_begin (&elf, 21);		/* EM_PPC64 */
  elf_symbols (&elf, 0x20000);
  elf_section (&elf, ".opd", 1, 0x20000, 0, &opd);
  elf_end (&elf);
  expect_symbol ("function descriptor", &elf.file, TEXT + 0x818, "first");

  /* The descriptor of "second" is cut off.  */
  set (&elf.file, elf_header (&elf, 4) + SH_SIZE, 0x42, WORD);
  expect_symbol ("function descriptor that is cut off", &elf.file, 0x20048,
		 "second");
}

/* The name in .gnu_debugaltlink has no zero byte.  The section behind it
   completes it to the name of a file that exists.  */

static void
test_unterminated_altlink (void)
{
  static struct elf_builder alt;
  static struct elf_builder elf;
  struct image link;
  struct image rest;
  char name[sizeof image_name + 8];

  elf_symbol_file (&alt);
  snprintf (name, sizeof name, "%s.alt", image_name);
  write_image (&alt.file, name);
  memset (&link, 0, sizeof link);
  put_bytes (&link, name, strlen (name) - 2);
  memset (&rest, 0, sizeof rest);
  put_text (&rest, "lt", 3);
  elf_begin (&elf, 0);
  elf_section (&elf, ".gnu_debugaltlink", 1, 0, 0, &link);
  elf_section (&elf, ".rest", 1, 0, 0, &rest);
  elf_end (&elf);
  expect_error ("alternate debug file name without an end", &elf.file,
		TEXT + 0x18, 0, "no symbol table");
  remove (name);
}

/* Debug sections that cannot be in the file.  */

static void
test_debug_section_range (void)
{
  static struct elf_builder elf;
  struct image content;
  size_t header;

  memset (&content, 0, sizeof content);
  pad (&content, 16);
  elf_begin (&elf, 0);
  elf_section (&elf, ".debug_info", 1, 0, 0, &content);
  elf_section (&elf, ".debug_line", 1, 0, 0, &content);
  elf_end (&elf);
  header = elf_header (&elf, 2);
  set (&elf.file, header + SH_OFFSET, 0, WORD);
  expect_error ("debug section at the start of the file", &elf.file, TEXT, 1,
		"debug section out of range");
  set (&elf.file, header + SH_OFFSET, 0x100, WORD);
  set (&elf.file, header + SH_SIZE, ~(uint64_t) 0, WORD);
  expect_error ("debug section with an overflow of its end", &elf.file, TEXT,
		1, sizeof (off_t) > WORD ? "" : "debug section out of range");
}

/* The number of sections is so large that the size of their headers does not
   fit in 32 bits.  */

static void
test_table_size (void)
{
  static struct elf_builder elf;

  elf_symbol_file (&elf);
  set (&elf.file, E_SHNUM, 0, 2);
  set (&elf.file, elf_header (&elf, 0) + SH_SIZE,
       (((uint64_t) 1 << 32) / (WORD == 8 ? 64 : 8)) + 1, WORD);
  expect_error ("too many sections", &elf.file, TEXT + 0x18, 0, "");
}

static void
test_files (void)
{
  static struct elf_builder elf;

  elf_symbol_file (&elf);
  expect_symbol ("first function", &elf.file, TEXT + 0x18, "first");
  expect_symbol ("second function", &elf.file, TEXT + 0x48, "second");
  elf.file.data[0] = 0;
  expect_error ("foreign file", &elf.file, TEXT + 0x18, 0, "not ELF");
  test_debuglink ();
  test_unterminated_names ();
  test_function_descriptors ();
  test_unterminated_altlink ();
  test_debug_section_range ();
  test_table_size ();

  /* Section headers and symbols that are not aligned.  */
  {
    struct image *file = &elf.file;
    size_t start;

    elf_symbol_file (&elf);
    start = elf_header (&elf, 0);

    memmove (file->data + start + 1, file->data + start, file->size - start);
    ++file->size;
    set (file, E_SHOFF, start + 1, WORD);
    expect_symbol ("unaligned section headers", file, TEXT + 0x18, "first");
  }
}

#endif /* defined (TEST_ELF) */

#if defined (TEST_MACHO) && defined (TEST_FILES)

#define TEXT 0x4000

/* Offsets in the file: the load command, the symbols, their names.  */
#define COMMAND 32
#define SYMBOLS (COMMAND + 24)
#define NAMES (SYMBOLS + 3 * 16)

/* An executable with the symbols "_first" at TEXT, "_second" at TEXT + 0x20
   and "_end".  */

static void
macho_file (struct image *file)
{
  static const unsigned int names[] = { 1, 8, 16 };
  size_t i;

  memset (file, 0, sizeof *file);
  put (file, 0xfeedfacf, 4);
  put (file, 0, 8);
  put (file, 2, 4);		/* MH_EXECUTE */
  put (file, 1, 4);		/* One load command of 24 bytes.  */
  put (file, 24, 4);
  pad (file, COMMAND);
  put (file, 2, 4);		/* LC_SYMTAB */
  put (file, 24, 4);
  put (file, SYMBOLS, 4);
  put (file, 3, 4);
  put (file, NAMES, 4);
  put (file, 21, 4);
  for (i = 0; i < 3; ++i)
    {
      put (file, names[i], 4);
      put (file, 0x0e, 1);	/* N_SECT */
      put (file, 1, 1);
      put (file, 0, 2);
      put (file, TEXT + i * 0x20, 8);
    }
  put (file, 0, 1);
  put_text (file, "_first", 7);
  put_text (file, "_second", 8);
  put_text (file, "_end", 5);
}

static void
test_files (void)
{
  static struct image file;

  macho_file (&file);
  expect_symbol ("first function", &file, TEXT + 0x18, "first");
  expect_symbol ("second function", &file, TEXT + 0x28, "second");
  expect_error ("no debug info", &file, TEXT, 1, "no debug info");

  set (&file, COMMAND + 4, 8, 4);
  expect_error ("load command that is too small", &file, TEXT + 0x18, 0,
		"load command size out of range");
  set (&file, COMMAND + 4, 32, 4);
  expect_error ("load command that is too large", &file, TEXT + 0x18, 0,
		"load command size out of range");

  macho_file (&file);
  set (&file, COMMAND + 20, 20, 4);
  expect_error ("symbol names without an end", &file, TEXT + 0x18, 0,
		"string table is not terminated");

  /* The size of the symbols does not fit in 32 bits.  */
  macho_file (&file);
  set (&file, COMMAND + 12, 0x10000001, 4);
  expect_error ("too many symbols", &file, TEXT + 0x18, 0, "");
}

#endif /* defined (TEST_MACHO) && defined (TEST_FILES) */

#if defined (TEST_PECOFF) && defined (TEST_FILES)

#define TEXT 0x401000

/* Offsets in the file: the PE header, the section header, the symbols, the
   string table.  */
#define HEADER 0x80
#define SECTION (HEADER + 24 + 240)
#define SYMBOLS (SECTION + 40)
#define NAMES (SYMBOLS + 2 * 18)

/* An executable with the functions "first" at TEXT + 0x10, the name in the
   symbol, and "second_function" at TEXT + 0x40, the name in the string
   table, which also has the name of a section.  */

static void
pecoff_file (struct image *file)
{
  memset (file, 0, sizeof *file);
  put_text (file, "MZ", 0x3c);
  put (file, HEADER, 4);
  pad (file, HEADER);
  put_text (file, "PE", 4);
  put (file, 0x8664, 2);
  put (file, 1, 2);
  put (file, 0, 4);
  put (file, SYMBOLS, 4);
  put (file, 2, 4);
  put (file, 240, 2);
  put (file, 0, 2);
  put (file, 0x20b, 2);		/* PE32+ */
  pad (file, HEADER + 24 + 24);
  put (file, 0x400000, 8);
  pad (file, SECTION);

  put_text (file, ".text", 8);
  put (file, 0x100, 4);
  put (file, 0x1000, 4);
  pad (file, SYMBOLS);

  put_text (file, "first", 8);
  put (file, 0x10, 4);
  put (file, 1, 2);
  put (file, 0x20, 2);
  put (file, 2, 2);
  put (file, 0, 4);
  put (file, 4, 4);
  put (file, 0x40, 4);
  put (file, 1, 2);
  put (file, 0x20, 2);
  put (file, 2, 2);

  put (file, 32, 4);
  put_text (file, "second_function", 16);
  put_text (file, ".debug_info", 12);
}

static void
test_files (void)
{
  static struct image file;

  pecoff_file (&file);
  expect_symbol ("first function", &file, TEXT + 0x18, "first");
  expect_symbol ("second function", &file, TEXT + 0x48, "second_function");
  expect_error ("no debug info", &file, TEXT, 1, "no debug info");

  set (&file, NAMES, 31, 4);
  expect_error ("names without an end", &file, TEXT + 0x18, 0,
		"string table is not terminated");

  /* The string table has only its length, and a symbol has no name.  */
  pecoff_file (&file);
  set (&file, NAMES, 4, 4);
  set (&file, SYMBOLS + 18 + 4, 0, 4);
  expect_symbol ("symbol without a name", &file, TEXT + 0x48, "");

  /* The section name has seven digits, and the bytes of the section size
     behind it are digits too.  */
  pecoff_file (&file);
  memcpy (file.data + SECTION, "/0000020", 8);
  set (&file, SECTION + 8, 0x39393939, 4);
  set (&file, SECTION + 16, 1, 4);
  set (&file, SECTION + 20, 0x40, 4);
  expect_error ("offset of the section name", &file, TEXT, 1, "DWARF");

  pecoff_file (&file);
  memcpy (file.data + SECTION, "/20\0\0\0\0", 8);
  set (&file, SECTION + 16, 16, 4);
  set (&file, SECTION + 20, 0, 4);
  expect_error ("debug section at the start of the file", &file, TEXT, 1,
		"debug section out of range");

  /* The size of the symbols does not fit in 32 bits.  */
  pecoff_file (&file);
  set (&file, HEADER + 16, 0xe38e38f, 4);
  expect_error ("too many symbols", &file, TEXT + 0x18, 0, "");

  /* Section headers that are not aligned.  */
  pecoff_file (&file);
  memmove (file.data + SECTION + 1, file.data + SECTION, file.size - SECTION);
  ++file.size;
  set (&file, HEADER + 12, SYMBOLS + 1, 4);
  set (&file, HEADER + 20, 241, 2);
  expect_symbol ("unaligned section headers", &file, TEXT + 0x18, "first");
}

#endif /* defined (TEST_PECOFF) && defined (TEST_FILES) */

#ifdef TEST_XCOFF

#if TEST_XCOFF == 64
#define WORD 8
#define TEXT 0x100000100ULL
#else
#define WORD 4
#define TEXT 0x10000100
#endif

#define IS_64 (WORD == 8)

/* The size of a line number.  */
#define LINE (WORD * 3 / 2)

/* Offsets in the file: the section header, the line numbers, the symbols,
   the string table.  A symbol and its auxiliary entry have 36 bytes.  */
#define SECTION (IS_64 ? 24 : 20)
#define LINES (SECTION + (IS_64 ? 72 : 40))
#define SYMBOLS (LINES + 6 * LINE)
#define NAMES (SYMBOLS + 7 * 36)

/* The offset of the number of symbols in the header.  */
#define NSYMS (IS_64 ? 20 : 12)

/* Offsets in a symbol, and that of the line pointer behind it.  */
#define N_OFFSET (IS_64 ? 8 : 4)
#define N_SCNUM 12
#define X_LNNOPTR (18 + (IS_64 ? 0 : 8))

/* Offsets in the section header.  */
#define S_SIZE (8 + 2 * WORD)
#define S_SCNPTR (8 + 3 * WORD)
#define S_FLAGS (IS_64 ? 64 : 36)

/* Append a symbol and an empty auxiliary entry.  Return its offset.  */

static size_t
xcoff_symbol (struct image *file, uint64_t value, uint32_t name,
	      unsigned int type, unsigned int sclass)
{
  size_t start = file->size;

  if (IS_64)
    put (file, value, 8);
  else
    put (file, 0, 4);
  put (file, name, 4);
  if (!IS_64)
    put (file, value, 4);
  put (file, 1, 2);
  put (file, type, 2);
  put (file, sclass, 1);
  put (file, 1, 1);
  pad (file, start + 36);
  return start;
}

/* Append the function NAME of 0x20 bytes with its line numbers at LINES,
   and the symbol ".bf" with the number of its first line.  */

static void
xcoff_function (struct image *file, uint64_t address, uint32_t name,
		uint64_t lines, unsigned int first_line)
{
  size_t start;

  start = xcoff_symbol (file, address, name, 0x20, 2);	/* C_EXT */
  set (file, start + X_LNNOPTR, lines, WORD);
  set (file, start + 18 + (IS_64 ? 8 : 4), 0x20, 4);
  start = xcoff_symbol (file, 0, 31, 0, 101);		/* C_FCN */
  set (file, start + 18 + (IS_64 ? 0 : 4), first_line, IS_64 ? 4 : 2);
}

static void
xcoff_line (struct image *file, uint64_t address, unsigned int line)
{
  put (file, address, WORD);
  put (file, line, WORD / 2);
}

/* An executable with the functions "first" of main.c at TEXT + 0x10 and
   "second" at TEXT + 0x40, which has the lines of the include file inc.h.  */

static void
xcoff_file (struct image *file)
{
  size_t start;

  memset (file, 0, sizeof *file);
  put (file, IS_64 ? 0767 : 0737, 2);
  put (file, 1, 2);
  put (file, 0, 4);
  put (file, SYMBOLS, WORD);
  if (!IS_64)
    put (file, 14, 4);
  put (file, 0, 4);
  if (IS_64)
    put (file, 14, 4);

  put_text (file, ".text", 8);
  put (file, TEXT, WORD);
  put (file, TEXT, WORD);
  put (file, 0x100, WORD);
  put (file, 0x100, WORD);
  put (file, 0, WORD);
  put (file, LINES, WORD);
  put (file, 0, WORD / 2);
  put (file, 6, WORD / 2);
  put (file, 0x20, 4);		/* STYP_TEXT */
  pad (file, LINES);

  xcoff_line (file, 0, 0);
  xcoff_line (file, TEXT + 0x10, 1);
  xcoff_line (file, TEXT + 0x18, 3);
  xcoff_line (file, 0, 0);
  xcoff_line (file, TEXT + 0x40, 5);
  xcoff_line (file, TEXT + 0x48, 7);

  start = xcoff_symbol (file, 0, 4, 0, 103);		/* C_FILE */
  memcpy (file->data + start + 18, "main.c", 6);
  xcoff_symbol (file, LINES + 3 * LINE, 25, 0, 108);	/* C_BINCL */
  xcoff_symbol (file, LINES + 5 * LINE, 25, 0, 109);	/* C_EINCL */
  xcoff_function (file, TEXT + 0x10, 10, LINES, 10);
  xcoff_function (file, TEXT + 0x40, 17, LINES + 3 * LINE, 30);

  put (file, 35, 4);
  put_text (file, ".file", 6);		/* Offset 4.  */
  put_text (file, ".first", 7);		/* Offset 10.  */
  put_text (file, ".second", 8);	/* Offset 17.  */
  put_text (file, "inc.h", 6);		/* Offset 25.  */
  put_text (file, ".bf", 4);		/* Offset 31.  */
}

/* Expect a line at PC.  */

static void
expect_line (const char *test, const struct image *image, uint64_t pc,
	     const char *filename, int lineno)
{
  struct lookup result = look_up (image, pc, 1);

  if (result.errors != 0 || strcmp (result.filename, filename) != 0
      || result.lineno != lineno)
    {
      fprintf (stderr, "%s: got %s:%d and error \"%s\", want %s:%d\n", test,
	       result.filename, result.lineno, result.message, filename,
	       lineno);
      ++failures;
    }
}

static void
test_files (void)
{
  static struct image file;

  xcoff_file (&file);
  expect_symbol ("first function", &file, TEXT + 0x18, "first");
  expect_symbol ("second function", &file, TEXT + 0x48, "second");
  expect_line ("line", &file, TEXT + 0x1c, "main.c", 12);
  expect_line ("line of an include file", &file, TEXT + 0x4c, "inc.h", 36);
  file.data[0] = 0x7f;
  expect_error ("foreign file", &file, TEXT + 0x18, 0, "not XCOFF");

  /* The string table has a negative size, or none at all.  */
  xcoff_file (&file);
  set (&file, NAMES, 0xffffffff, 4);
  expect_symbol ("negative size of the names", &file, TEXT + 0x18, "(null)");
  set (&file, NAMES, 0, 4);
  expect_symbol ("no names", &file, TEXT + 0x18, "(null)");

  xcoff_file (&file);
  set (&file, NAMES, 34, 4);
  expect_error ("names without an end", &file, TEXT + 0x18, 0,
		"string table is not terminated");

  /* The symbol table ends before the auxiliary entry of "second".  */
  xcoff_file (&file);
  set (&file, NSYMS, 11, 4);
  memmove (file.data + SYMBOLS + 11 * 18, file.data + NAMES, 35);
  expect_symbol ("symbol before the cut", &file, TEXT + 0x18, "first");
  expect_symbol ("symbol without its auxiliary entry", &file, TEXT + 0x40,
		 "(null)");

  xcoff_file (&file);
  set (&file, SYMBOLS + 3 * 36 + N_SCNUM, 0x7fff, 2);
  expect_symbol ("section number out of range", &file, TEXT + 0x18,
		 "(null)");
  expect_line ("line with a section number out of range", &file, TEXT + 0x1c,
	       "(null)", 0);

  xcoff_file (&file);
  set (&file, SYMBOLS + 3 * 36 + X_LNNOPTR, ~(uint64_t) 0, WORD);
  expect_line ("line pointer out of range", &file, TEXT + 0x1c, "(null)", 0);

  /* The offset of the name of the include file is out of range.  */
  xcoff_file (&file);
  set (&file, SYMBOLS + 2 * 36 + N_OFFSET, 0xffff, 4);
  expect_line ("include file without a name", &file, TEXT + 0x4c, "main.c",
	       36);

  /* Make .text at the same time a DWARF section, which gets no line
     numbers.  */
  xcoff_file (&file);
  set (&file, 2, 2, 2);
  memmove (file.data + SECTION + 2 * (LINES - SECTION),
	   file.data + LINES, file.size - LINES);
  memcpy (file.data + LINES, file.data + SECTION, LINES - SECTION);
  file.size += LINES - SECTION;
  set (&file, 8, SYMBOLS + LINES - SECTION, WORD);
  set (&file, LINES + S_FLAGS, 0x10010, 4);	/* SSUBTYP_DWINFO */
  set (&file, LINES + S_SCNPTR, 0, WORD);
  expect_error ("debug section at the start of the file", &file, TEXT, 1,
		"section out of range");
  set (&file, LINES + S_SCNPTR, 0x100, WORD);
  set (&file, LINES + S_SIZE, ~(uint64_t) 0, WORD);
  expect_error ("debug section with an overflow of its end", &file, TEXT, 1,
		"");

  /* There is only the symbol of the file, and no function.  */
  xcoff_file (&file);
  set (&file, NSYMS, 2, 4);
  memmove (file.data + SYMBOLS + 36, file.data + NAMES, 35);
  expect_line ("no functions", &file, TEXT + 0x1c, "(null)", 0);

  /* The size of the symbols does not fit in 32 bits.  */
  xcoff_file (&file);
  set (&file, NSYMS, 0xe38e38f, 4);
  expect_error ("too many symbols", &file, TEXT + 0x18, 0, "");
}

#endif /* defined (TEST_XCOFF) */

static int
ignore_full (void *data ATTRIBUTE_UNUSED, uintptr_t pc ATTRIBUTE_UNUSED,
	     const char *filename ATTRIBUTE_UNUSED,
	     int lineno ATTRIBUTE_UNUSED,
	     const char *function ATTRIBUTE_UNUSED)
{
  return 0;
}

static int
ignore_simple (void *data ATTRIBUTE_UNUSED, uintptr_t pc ATTRIBUTE_UNUSED)
{
  return 0;
}

static void
ignore_symbol (void *data ATTRIBUTE_UNUSED, uintptr_t pc ATTRIBUTE_UNUSED,
	       const char *symname ATTRIBUTE_UNUSED,
	       uintptr_t symval ATTRIBUTE_UNUSED,
	       uintptr_t symsize ATTRIBUTE_UNUSED)
{
}

/* The error callback may be NULL.  Cause errors with an unsupported flag
   and with a file that is not an object file.  Each function gets a state
   of its own, because only the first call reads the file; the second one
   finds that this has failed.  */

static void
test_null_error_callback (const char *program)
{
  static const char zeros[256];
  char name[200];
  struct backtrace_state *states[3];
  FILE *f;
  int failed;
  int i;

  snprintf (name, sizeof name, "%s.zeros", base (program));
  f = fopen (name, "wb");
  if (f == NULL
      || fwrite (zeros, 1, sizeof zeros, f) != sizeof zeros
      || fclose (f) != 0)
    {
      perror (name);
      exit (EXIT_FAILURE);
    }

  failed = backtrace_create_state (NULL, 1 << 30, NULL, NULL) != NULL;
  for (i = 0; i < 3; ++i)
    {
      states[i] = backtrace_create_state (name, BACKTRACE_SUPPORTS_THREADS,
					  NULL, NULL);
      if (states[i] == NULL)
	{
	  fprintf (stderr, "NULL error callback: no state\n");
	  exit (EXIT_FAILURE);
	}
    }

  for (i = 0; i < 2; ++i)
    {
      if (backtrace_pcinfo (states[0], 1, ignore_full, NULL, NULL) != 0)
	failed = 1;
      backtrace_syminfo (states[1], 1, ignore_symbol, NULL, NULL);
      if (backtrace_full (states[2], 0, ignore_full, NULL, NULL) != 0)
	failed = 1;
      if (backtrace_simple (states[2], 0, ignore_simple, NULL, NULL) != 0)
	failed = 1;
    }

  remove (name);
  printf ("%s: NULL error callback\n", failed ? "FAIL" : "PASS");
  if (failed)
    ++failures;
}

int
main (int argc ATTRIBUTE_UNUSED, char **argv)
{
  state = backtrace_create_state (argv[0], BACKTRACE_SUPPORTS_THREADS,
				  error_callback_create, NULL);

  test_null_error_callback (argv[0]);

#ifdef TEST_FILES
  snprintf (image_name, sizeof image_name, "%s.image", base (argv[0]));
  test_files ();
#endif

  exit (failures ? EXIT_FAILURE : EXIT_SUCCESS);
}
