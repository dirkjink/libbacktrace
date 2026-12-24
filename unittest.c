/* unittest.c -- Test for libbacktrace library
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

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "filenames.h"

#include "backtrace.h"
#include "backtrace-supported.h"

#include "testlib.h"

#include "internal.h"

static unsigned count;

static void
error_callback (void *vdata ATTRIBUTE_UNUSED, const char *msg ATTRIBUTE_UNUSED,
		int errnum ATTRIBUTE_UNUSED)
{
  ++count;
}

static int
test1 (void)
{
  int res;
  int failed;

  struct backtrace_vector vec;

  memset (&vec, 0, sizeof vec);

  backtrace_vector_grow (state, 100, error_callback, NULL, &vec);
  vec.alc += vec.size;
  vec.size = 0;

  count = 0;
  res = backtrace_vector_release (state, &vec, error_callback, NULL);
  failed = res != 1 || count != 0 || vec.base != NULL;

  printf ("%s: unittest backtrace_vector_release size == 0\n",
	  failed ? "FAIL": "PASS");

  if (failed)
    ++failures;

  return failures;
}

/* Freeing a NULL pointer must do nothing, whatever the size.  If it was
   added to the free list this crashes.  */

static int
test2 (void)
{
  void *p;
  int failed;

  count = 0;
  backtrace_free (state, NULL, 784, error_callback, NULL);
  p = backtrace_alloc (state, 16, error_callback, NULL);
  failed = count != 0 || p == NULL;
  if (p != NULL)
    backtrace_free (state, p, 16, error_callback, NULL);

  printf ("%s: unittest backtrace_free NULL\n", failed ? "FAIL": "PASS");

  if (failed)
    ++failures;

  return failures;
}

/* A buffer used to build DWARF sections.  */

struct section
{
  unsigned char buf[256];
  size_t len;
};

/* Append SIZE bytes to a section.  */

static void
add_bytes (struct section *s, const void *p, size_t size)
{
  assert (s->len + size <= sizeof s->buf);
  memcpy (s->buf + s->len, p, size);
  s->len += size;
}

/* Append a string, including the terminating zero byte.  */

static void
add_string (struct section *s, const char *p)
{
  add_bytes (s, p, strlen (p) + 1);
}

/* Store a little-endian 32-bit value.  */

static void
set_u32 (unsigned char *p, size_t val)
{
  p[0] = val & 0xff;
  p[1] = (val >> 8) & 0xff;
  p[2] = (val >> 16) & 0xff;
  p[3] = (val >> 24) & 0xff;
}

/* Callback for test3: save a copy of the file name.  */

static int
filename_callback (void *vdata, uintptr_t pc ATTRIBUTE_UNUSED,
		   const char *filename, int lineno ATTRIBUTE_UNUSED,
		   const char *function ATTRIBUTE_UNUSED)
{
  if (filename != NULL)
    snprintf ((char *) vdata, 64, "%s", filename);
  return 0;
}

/* The abbreviations for the unit that build_line_test builds.  */

static const unsigned char line_abbrev[] =
  {
    1, 0x11, 0,	/* DW_TAG_compile_unit, no children */
    0x10, 0x17,	/* DW_AT_stmt_list, DW_FORM_sec_offset */
    0x03, 0x08,	/* DW_AT_name, DW_FORM_string */
    0x1b, 0x08,	/* DW_AT_comp_dir, DW_FORM_string */
    0x11, 0x01,	/* DW_AT_low_pc, DW_FORM_addr */
    0x12, 0x06,	/* DW_AT_high_pc, DW_FORM_data4 */
    0, 0, 0
  };

/* Build a unit with a line table that has "r.c" in the directory "../sub", at
   address 0x1000, and "m.c" in the compilation directory, at address
   0x1010.  */

static void
build_line_test (int version, const char *comp_dir, struct section *info,
		 struct section *line)
{
  static const unsigned char unit4[] = { 0, 0, 0, 0, 4, 0, 0, 0, 0, 0, 4 };
  static const unsigned char unit5[] = { 0, 0, 0, 0, 5, 0, 1, 4, 0, 0, 0, 0 };
  static const unsigned char die[] = { 1, 0, 0, 0, 0 };
  static const unsigned char range[] = { 0, 0x10, 0, 0, 0x20, 0, 0, 0 };
  static const unsigned char line4[] = { 0, 0, 0, 0, 4, 0, 0, 0, 0, 0 };
  static const unsigned char line5[] = { 0, 0, 0, 0, 5, 0, 4, 0, 0, 0, 0, 0 };
  static const unsigned char params[] =
    {
      1, 1, 1, 0xfb, 14, 13,			/* up to opcode_base */
      0, 1, 1, 1, 1, 0, 0, 0, 1, 0, 0, 1	/* opcode lengths */
    };
  static const unsigned char dirs5[] =
    {
      1, 1, 0x08,	/* DW_LNCT_path, DW_FORM_string */
      2			/* two directories */
    };
  static const unsigned char files5[] =
    {
      2, 1, 0x08,	/* DW_LNCT_path, DW_FORM_string */
      2, 0x0b,		/* DW_LNCT_directory_index, DW_FORM_data1 */
      3			/* three files */
    };
  static const unsigned char dir0[] = { 0, 0, 0 };
  static const unsigned char dir1[] = { 1, 0, 0 };
  static const unsigned char program[] =
    {
      0, 5, 2, 0, 0x10, 0, 0,	/* DW_LNE_set_address 0x1000 */
      1,			/* DW_LNS_copy */
      4, 2,			/* DW_LNS_set_file 2 */
      2, 0x10,			/* DW_LNS_advance_pc 0x10 */
      1,			/* DW_LNS_copy */
      2, 0x10,			/* DW_LNS_advance_pc 0x10 */
      0, 1, 1			/* DW_LNE_end_sequence */
    };
  size_t header_length_offset;

  memset (info, 0, sizeof *info);
  if (version < 5)
    add_bytes (info, unit4, sizeof unit4);
  else
    add_bytes (info, unit5, sizeof unit5);
  add_bytes (info, die, sizeof die);
  add_string (info, "m.c");
  add_string (info, comp_dir);
  add_bytes (info, range, sizeof range);
  set_u32 (info->buf, info->len - 4);

  memset (line, 0, sizeof *line);
  if (version < 5)
    add_bytes (line, line4, sizeof line4);
  else
    add_bytes (line, line5, sizeof line5);
  header_length_offset = line->len - 4;
  add_bytes (line, params, sizeof params);
  if (version < 5)
    {
      add_string (line, "../sub");
      add_string (line, "");
      add_string (line, "r.c");
      add_bytes (line, dir1, 3);
      add_string (line, "m.c");
      add_bytes (line, dir0, 3);
      add_string (line, "");
    }
  else
    {
      add_bytes (line, dirs5, sizeof dirs5);
      add_string (line, comp_dir);
      add_string (line, "../sub");
      add_bytes (line, files5, sizeof files5);
      add_string (line, "m.c");
      add_bytes (line, dir0, 1);
      add_string (line, "r.c");
      add_bytes (line, dir1, 1);
      add_string (line, "m.c");
      add_bytes (line, dir0, 1);
    }
  set_u32 (line->buf + header_length_offset,
	   line->len - header_length_offset - 4);
  add_bytes (line, program, sizeof program);
  set_u32 (line->buf, line->len - 4);
}

/* Test the file names that we build for a line table with a relative
   directory.  */

static int
test3 (int version, const char *comp_dir, const char *want_r,
       const char *want_m)
{
  struct section info;
  struct section line;
  struct dwarf_sections sections;
  struct libbacktrace_base_address base_address;
  struct backtrace_state *dwarf_state;
  fileline fileline_fn;
  char got_r[64];
  char got_m[64];
  int failed;

  build_line_test (version, comp_dir, &info, &line);

  memset (&sections, 0, sizeof sections);
  sections.data[DEBUG_INFO] = info.buf;
  sections.size[DEBUG_INFO] = info.len;
  sections.data[DEBUG_ABBREV] = line_abbrev;
  sections.size[DEBUG_ABBREV] = sizeof line_abbrev;
  sections.data[DEBUG_LINE] = line.buf;
  sections.size[DEBUG_LINE] = line.len;
  memset (&base_address, 0, sizeof base_address);

  count = 0;
  got_r[0] = '\0';
  got_m[0] = '\0';
  dwarf_state = backtrace_create_state (NULL, BACKTRACE_SUPPORTS_THREADS,
					error_callback_create, NULL);
  failed = !backtrace_dwarf_add (dwarf_state, base_address, &sections, 0, NULL,
				 error_callback, NULL, &fileline_fn, NULL);
  if (!failed)
    {
      fileline_fn (dwarf_state, 0x1004, filename_callback, error_callback,
		   got_r);
      fileline_fn (dwarf_state, 0x1014, filename_callback, error_callback,
		   got_m);
    }
  if (count != 0 || strcmp (got_r, want_r) != 0 || strcmp (got_m, want_m) != 0)
    {
      fprintf (stderr, "test3: got \"%s\" and \"%s\", want \"%s\" and \"%s\"\n",
	       got_r, got_m, want_r, want_m);
      failed = 1;
    }

  printf ("%s: unittest DWARF %d file names in %s\n", failed ? "FAIL": "PASS",
	  version, comp_dir);

  if (failed)
    ++failures;

  return failures;
}

/* The address of the only symbol that fake_syminfo knows.  */

#define FAKE_SYMBOL_PC 0x2000

/* A syminfo function that knows one symbol.  */

static void
fake_syminfo (struct backtrace_state *fake_state, uintptr_t pc,
	      backtrace_syminfo_callback callback,
	      backtrace_error_callback fake_error_callback ATTRIBUTE_UNUSED,
	      void *data)
{
  struct backtrace_moredata md;

  if (fake_state->moredata)
    {
      memset (&md, 0, sizeof md);
      md.backtrace_version = BACKTRACE_MOREDATA_VERSION;
      md.backtrace_data = data;
      data = &md;
    }
  if (pc == FAKE_SYMBOL_PC)
    callback (data, pc, "fake_symbol", pc, 1);
  else
    callback (data, pc, NULL, 0, 0);
}

/* A syminfo function for a program without a symbol table.  */

static void
fake_nosyms (struct backtrace_state *fake_state ATTRIBUTE_UNUSED,
	     uintptr_t pc ATTRIBUTE_UNUSED,
	     backtrace_syminfo_callback callback ATTRIBUTE_UNUSED,
	     backtrace_error_callback fake_error_callback, void *data)
{
  fake_error_callback (data, "no symbol table", -1);
}

/* Callback for test4: save a copy of the function name.  */

static int
symname_callback (void *vdata, uintptr_t pc ATTRIBUTE_UNUSED,
		  const char *filename ATTRIBUTE_UNUSED,
		  int lineno ATTRIBUTE_UNUSED, const char *function)
{
  snprintf ((char *) vdata, 64, "%s", function == NULL ? "NULL" : function);
  return 0;
}

/* The same for a state that passes additional data.  */

static int
symname_callback_moredata (void *vdata, uintptr_t pc, const char *filename,
			   int lineno, const char *function)
{
  struct backtrace_moredata *md = (struct backtrace_moredata *) vdata;

  return symname_callback (md->backtrace_data, pc, filename, lineno, function);
}

/* Look up PC in a state that has debug info, but none for PC.  The function
   name must come from SYMINFO_FN.  */

static int
test4 (const char *name, int moredata, syminfo syminfo_fn, uintptr_t pc,
       const char *want)
{
  struct dwarf_sections sections;
  struct libbacktrace_base_address base_address;
  struct backtrace_state *dwarf_state;
  fileline fileline_fn;
  char got[64];
  int failed;

  memset (&sections, 0, sizeof sections);
  memset (&base_address, 0, sizeof base_address);
  count = 0;
  got[0] = '\0';
  dwarf_state = backtrace_create_state (NULL,
					(BACKTRACE_SUPPORTS_THREADS
					 | (moredata ? 2 : 0)),
					error_callback_create, NULL);
  dwarf_state->syminfo_fn = syminfo_fn;
  failed = !backtrace_dwarf_add (dwarf_state, base_address, &sections, 0, NULL,
				 error_callback, NULL, &fileline_fn, NULL);
  if (!failed)
    fileline_fn (dwarf_state, pc,
		 moredata ? symname_callback_moredata : symname_callback,
		 error_callback, got);
  if (count != 0 || strcmp (got, want) != 0)
    {
      fprintf (stderr, "test4: got \"%s\" and %u errors, want \"%s\"\n", got,
	       count, want);
      failed = 1;
    }

  printf ("%s: unittest symbol table fallback, %s%s\n",
	  failed ? "FAIL": "PASS", name, moredata ? " moredata" : "");

  if (failed)
    ++failures;

  return failures;
}

/* Read the line table of SECTIONS, which is corrupt.  This must not crash.
   WANT_ERROR is whether it must report an error.  */

static int
test5 (const char *name, const struct dwarf_sections *sections, int want_error)
{
  struct libbacktrace_base_address base_address;
  struct backtrace_state *dwarf_state;
  fileline fileline_fn;
  char got[64];
  int failed;

  memset (&base_address, 0, sizeof base_address);
  count = 0;
  got[0] = '\0';
  dwarf_state = backtrace_create_state (NULL, BACKTRACE_SUPPORTS_THREADS,
					error_callback_create, NULL);
  if (backtrace_dwarf_add (dwarf_state, base_address, sections, 0, NULL,
			   error_callback, NULL, &fileline_fn, NULL))
    fileline_fn (dwarf_state, 0x1004, filename_callback, error_callback, got);
  failed = (count != 0) != want_error;

  printf ("%s: unittest corrupt DWARF, %s\n", failed ? "FAIL": "PASS", name);

  if (failed)
    ++failures;

  return failures;
}

/* Test corrupt line tables.  */

static void
test_corrupt_lines (void)
{
  /* The number of directories, whose size overflows to 0.  */
  static const unsigned char many[] =
    { 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x20 };
  struct section info;
  struct section line;
  struct dwarf_sections sections;
  unsigned char *exact;

  memset (&sections, 0, sizeof sections);
  sections.data[DEBUG_INFO] = info.buf;
  sections.data[DEBUG_ABBREV] = line_abbrev;
  sections.size[DEBUG_ABBREV] = sizeof line_abbrev;
  sections.data[DEBUG_LINE] = line.buf;

  build_line_test (5, "/build", &info, &line);
  sections.size[DEBUG_INFO] = info.len;
  sections.size[DEBUG_LINE] = line.len;
  assert (line.buf[13] == 1 && line.buf[16] == 14 && line.buf[33] == 2);
  line.buf[13] = 0;
  test5 ("no operations per instruction", &sections, 0);
  line.buf[13] = 1;
  line.buf[16] = 0;
  test5 ("line range 0", &sections, 1);

  build_line_test (5, "/build", &info, &line);
  memmove (line.buf + 33 + sizeof many, line.buf + 34, line.len - 34);
  memcpy (line.buf + 33, many, sizeof many);
  line.len += sizeof many - 1;
  set_u32 (line.buf, line.len - 4);
  sections.size[DEBUG_LINE] = line.len;
  test5 ("too many directories", &sections, 1);

  /* The section has the exact size, so that memory checkers notice an access
     outside of it.  */
  build_line_test (5, "/build", &info, &line);
  set_u32 (line.buf, line.len + 100);
  exact = (unsigned char *) malloc (line.len);
  assert (exact != NULL);
  memcpy (exact, line.buf, line.len);
  sections.data[DEBUG_LINE] = exact;
  sections.size[DEBUG_LINE] = line.len;
  test5 ("line table too long", &sections, 1);
  free (exact);
}

/* Test offsets and strings outside of their sections.  */

static void
test_corrupt_offsets (void)
{
  static const unsigned char strx_abbrev[] =
    {
      1, 0x11, 0,	/* DW_TAG_compile_unit, no children */
      0x72, 0x17,	/* DW_AT_str_offsets_base, DW_FORM_sec_offset */
      0x03, 0x1a,	/* DW_AT_name, DW_FORM_strx */
      0, 0, 0
    };
  /* The index 2^62, whose offset overflows to 0.  */
  static const unsigned char strx_info[] =
    {
      23, 0, 0, 0, 5, 0, 1, 8, 0, 0, 0, 0,
      1, 0, 0, 0, 0,
      0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x40, 0
    };
  static const unsigned char strp_abbrev[] =
    {
      1, 0x11, 0,	/* DW_TAG_compile_unit, no children */
      0x03, 0x0e,	/* DW_AT_name, DW_FORM_strp */
      0, 0, 0
    };
  static const unsigned char strp_info[] =
    { 12, 0, 0, 0, 4, 0, 0, 0, 0, 0, 8, 1, 0, 0, 0, 0 };
  static const unsigned char zeros[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
  static const unsigned char unterminated[] = { 'm', '.', 'c' };
  struct dwarf_sections sections;

  memset (&sections, 0, sizeof sections);
  sections.data[DEBUG_INFO] = strx_info;
  sections.size[DEBUG_INFO] = sizeof strx_info;
  sections.data[DEBUG_ABBREV] = strx_abbrev;
  sections.size[DEBUG_ABBREV] = sizeof strx_abbrev;
  sections.data[DEBUG_STR_OFFSETS] = zeros;
  sections.size[DEBUG_STR_OFFSETS] = sizeof zeros;
  sections.data[DEBUG_STR] = zeros;
  sections.size[DEBUG_STR] = sizeof zeros;
  test5 ("string index out of range", &sections, 1);

  memset (&sections, 0, sizeof sections);
  sections.data[DEBUG_INFO] = strp_info;
  sections.size[DEBUG_INFO] = sizeof strp_info;
  sections.data[DEBUG_ABBREV] = strp_abbrev;
  sections.size[DEBUG_ABBREV] = sizeof strp_abbrev;
  sections.data[DEBUG_STR] = unterminated;
  sections.size[DEBUG_STR] = sizeof unterminated;
  test5 ("string without an end", &sections, 1);
}

/* Test entries that are nested too deeply, or refer to themselves.  */

static void
test_corrupt_nesting (void)
{
  static const unsigned char block_abbrev[] =
    {
      1, 0x0b, 1,	/* DW_TAG_lexical_block, with children */
      0, 0, 0
    };
  static const unsigned char unit4[] = { 0, 0, 0, 0, 4, 0, 0, 0, 0, 0, 4 };
  static const unsigned char self_abbrev[] =
    {
      1, 0x11, 1,	/* DW_TAG_compile_unit, with children */
      0x11, 0x01,	/* DW_AT_low_pc, DW_FORM_addr */
      0x12, 0x06,	/* DW_AT_high_pc, DW_FORM_data4 */
      0x10, 0x17,	/* DW_AT_stmt_list, DW_FORM_sec_offset */
      0, 0,
      2, 0x2e, 0,	/* DW_TAG_subprogram, no children */
      0x31, 0x13,	/* DW_AT_abstract_origin, DW_FORM_ref4 */
      0x11, 0x01,	/* DW_AT_low_pc, DW_FORM_addr */
      0x12, 0x06,	/* DW_AT_high_pc, DW_FORM_data4 */
      0, 0, 0
    };
  static const unsigned char self_die[] =
    {
      1, 0, 0x10, 0, 0, 0x20, 0, 0, 0, 0, 0, 0, 0,
      2, 24, 0, 0, 0, 0, 0x10, 0, 0, 0x20, 0, 0, 0,	/* at offset 24 */
      0
    };
  const size_t nested_len = 100000;
  struct section info;
  struct section line;
  struct dwarf_sections sections;
  unsigned char *nested;

  nested = (unsigned char *) malloc (nested_len);
  assert (nested != NULL);
  memset (nested, 1, nested_len);
  memcpy (nested, unit4, sizeof unit4);
  set_u32 (nested, nested_len - 4);
  memset (&sections, 0, sizeof sections);
  sections.data[DEBUG_INFO] = nested;
  sections.size[DEBUG_INFO] = nested_len;
  sections.data[DEBUG_ABBREV] = block_abbrev;
  sections.size[DEBUG_ABBREV] = sizeof block_abbrev;
  test5 ("deeply nested entries", &sections, 1);
  free (nested);

  build_line_test (4, "/build", &info, &line);
  memset (&info, 0, sizeof info);
  add_bytes (&info, unit4, sizeof unit4);
  add_bytes (&info, self_die, sizeof self_die);
  set_u32 (info.buf, info.len - 4);
  memset (&sections, 0, sizeof sections);
  sections.data[DEBUG_INFO] = info.buf;
  sections.size[DEBUG_INFO] = info.len;
  sections.data[DEBUG_ABBREV] = self_abbrev;
  sections.size[DEBUG_ABBREV] = sizeof self_abbrev;
  sections.data[DEBUG_LINE] = line.buf;
  sections.size[DEBUG_LINE] = line.len;
  test5 ("reference to itself", &sections, 1);
}

int
main (int argc ATTRIBUTE_UNUSED, char **argv)
{
  int i;

  state = backtrace_create_state (argv[0], BACKTRACE_SUPPORTS_THREADS,
				  error_callback_create, NULL);

  test1 ();
  test2 ();
  test3 (4, "/build", "/build/../sub/r.c", "/build/m.c");
  test3 (5, "/build", "/build/../sub/r.c", "/build/m.c");
  test3 (4, ".", "../sub/r.c", "./m.c");
  test3 (5, ".", "../sub/r.c", "./m.c");
  for (i = 0; i < 2; ++i)
    {
      test4 ("symbol", i, fake_syminfo, FAKE_SYMBOL_PC, "fake_symbol");
      test4 ("no symbol", i, fake_syminfo, FAKE_SYMBOL_PC + 1, "NULL");
      test4 ("no symbol table", i, fake_nosyms, FAKE_SYMBOL_PC, "NULL");
      test4 ("no function", i, NULL, FAKE_SYMBOL_PC, "NULL");
    }
  test_corrupt_lines ();
  test_corrupt_offsets ();
  test_corrupt_nesting ();

  exit (failures ? EXIT_FAILURE : EXIT_SUCCESS);
}
