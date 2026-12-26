// SPDX-FileCopyrightText: 2018-2026 Free Software Foundation, Inc.
//
// SPDX-License-Identifier: BSD-3-Clause

// Test for libstacktrail library.

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/testing/testlib.h>

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned count;

static void error_callback(void *vdata ATTRIBUTE_UNUSED,
                           const char *msg ATTRIBUTE_UNUSED,
                           int errnum ATTRIBUTE_UNUSED) {
  ++count;
}

static int test_vector_release(void) {
  int res;
  int failed;

  struct stacktrail_vector vec;

  memset(&vec, 0, sizeof vec);

  stacktrail_vector_grow(state, &vec, 100, error_callback, NULL);
  vec.alc += vec.size;
  vec.size = 0;

  count = 0;
  res = stacktrail_vector_release(state, &vec, error_callback, NULL);
  failed = res != 1 || count != 0 || vec.base != NULL;

  check_that("unittest stacktrail_vector_release size == 0", !failed);

  return failures;
}

// Freeing a NULL pointer must do nothing, whatever the size.  If it was
// added to the free list this crashes.

static int test_free_null(void) {
  void *p;
  int failed;

  count = 0;
  stacktrail_free(state, NULL, 784, error_callback, NULL);
  p = stacktrail_alloc(state, 16, error_callback, NULL);
  failed = count != 0 || p == NULL;
  if (p != NULL) {
    stacktrail_free(state, p, 16, error_callback, NULL);
  }

  check_that("unittest stacktrail_free NULL", !failed);

  return failures;
}

// A buffer used to build DWARF sections.

struct section {
  unsigned char buf[256];
  size_t len;
};

// Append SIZE bytes to a section.

static void add_bytes(struct section *s, const void *p, size_t size) {
  assert(s->len + size <= sizeof s->buf);
  memcpy(s->buf + s->len, p, size);
  s->len += size;
}

// Append a string, including the terminating zero byte.

static void add_string(struct section *s, const char *p) {
  add_bytes(s, p, strlen(p) + 1);
}

// Store a little-endian 32-bit value.

static void set_u32(unsigned char *p, size_t val) {
  p[0] = val & 0xff;
  p[1] = (val >> 8) & 0xff;
  p[2] = (val >> 16) & 0xff;
  p[3] = (val >> 24) & 0xff;
}

// Callback for test_file_names: save a copy of the file name.

static int filename_callback(void *vdata, uintptr_t pc ATTRIBUTE_UNUSED,
                             const char *filename, int lineno ATTRIBUTE_UNUSED,
                             const char *function ATTRIBUTE_UNUSED) {
  if (filename != NULL) {
    snprintf((char *)vdata, 64, "%s", filename);
  }
  return 0;
}

// Test the file names that we build for a line table with a relative
// directory.  The table has "r.c" in the directory "../sub", at address
// 0x1000, and "m.c" in the compilation directory, at address 0x1010.

static int test_file_names(int version, const char *comp_dir,
                           const char *want_r, const char *want_m) {
  static const unsigned char abbrev[] = {
      1,    0x11, 0,  // DW_TAG_compile_unit, no children
      0x10, 0x17,     // DW_AT_stmt_list, DW_FORM_sec_offset
      0x03, 0x08,     // DW_AT_name, DW_FORM_string
      0x1b, 0x08,     // DW_AT_comp_dir, DW_FORM_string
      0x11, 0x01,     // DW_AT_low_pc, DW_FORM_addr
      0x12, 0x06,     // DW_AT_high_pc, DW_FORM_data4
      0,    0,    0};
  static const unsigned char unit4[] = {0, 0, 0, 0, 4, 0, 0, 0, 0, 0, 4};
  static const unsigned char unit5[] = {0, 0, 0, 0, 5, 0, 1, 4, 0, 0, 0, 0};
  static const unsigned char die[] = {1, 0, 0, 0, 0};
  static const unsigned char range[] = {0, 0x10, 0, 0, 0x20, 0, 0, 0};
  static const unsigned char line4[] = {0, 0, 0, 0, 4, 0, 0, 0, 0, 0};
  static const unsigned char line5[] = {0, 0, 0, 0, 5, 0, 4, 0, 0, 0, 0, 0};
  static const unsigned char params[] = {
      1, 1, 1, 0xfb, 14, 13,                   // up to opcode_base
      0, 1, 1, 1,    1,  0,  0, 0, 1, 0, 0, 1  // opcode lengths
  };
  static const unsigned char dirs5[] = {
      1, 1, 0x08,  // DW_LNCT_path, DW_FORM_string
      2            // two directories
  };
  static const unsigned char files5[] = {
      2, 1,    0x08,  // DW_LNCT_path, DW_FORM_string
      2, 0x0b,        // DW_LNCT_directory_index, DW_FORM_data1
      3               // three files
  };
  static const unsigned char dir0[] = {0, 0, 0};
  static const unsigned char dir1[] = {1, 0, 0};
  static const unsigned char program[] = {
      0, 5,    2, 0, 0x10, 0, 0,  // DW_LNE_set_address 0x1000
      1,                          // DW_LNS_copy
      4, 2,                       // DW_LNS_set_file 2
      2, 0x10,                    // DW_LNS_advance_pc 0x10
      1,                          // DW_LNS_copy
      2, 0x10,                    // DW_LNS_advance_pc 0x10
      0, 1,    1                  // DW_LNE_end_sequence
  };
  struct section info;
  struct section line;
  struct dwarf_sections sections;
  struct stacktrail_base_address base_address;
  struct stacktrail_state *dwarf_state;
  fileline fileline_fn;
  char got_r[64];
  char got_m[64];
  char test[64];
  size_t header_length_offset;
  int failed;

  memset(&info, 0, sizeof info);
  if (version < 5) {
    add_bytes(&info, unit4, sizeof unit4);
  } else {
    add_bytes(&info, unit5, sizeof unit5);
  }
  add_bytes(&info, die, sizeof die);
  add_string(&info, "m.c");
  add_string(&info, comp_dir);
  add_bytes(&info, range, sizeof range);
  set_u32(info.buf, info.len - 4);

  memset(&line, 0, sizeof line);
  if (version < 5) {
    add_bytes(&line, line4, sizeof line4);
  } else {
    add_bytes(&line, line5, sizeof line5);
  }
  header_length_offset = line.len - 4;
  add_bytes(&line, params, sizeof params);
  if (version < 5) {
    add_string(&line, "../sub");
    add_string(&line, "");
    add_string(&line, "r.c");
    add_bytes(&line, dir1, 3);
    add_string(&line, "m.c");
    add_bytes(&line, dir0, 3);
    add_string(&line, "");
  } else {
    add_bytes(&line, dirs5, sizeof dirs5);
    add_string(&line, comp_dir);
    add_string(&line, "../sub");
    add_bytes(&line, files5, sizeof files5);
    add_string(&line, "m.c");
    add_bytes(&line, dir0, 1);
    add_string(&line, "r.c");
    add_bytes(&line, dir1, 1);
    add_string(&line, "m.c");
    add_bytes(&line, dir0, 1);
  }
  set_u32(line.buf + header_length_offset, line.len - header_length_offset - 4);
  add_bytes(&line, program, sizeof program);
  set_u32(line.buf, line.len - 4);

  memset(&sections, 0, sizeof sections);
  sections.data[DEBUG_INFO] = info.buf;
  sections.size[DEBUG_INFO] = info.len;
  sections.data[DEBUG_ABBREV] = abbrev;
  sections.size[DEBUG_ABBREV] = sizeof abbrev;
  sections.data[DEBUG_LINE] = line.buf;
  sections.size[DEBUG_LINE] = line.len;
  memset(&base_address, 0, sizeof base_address);

  count = 0;
  got_r[0] = '\0';
  got_m[0] = '\0';
  dwarf_state = stacktrail_create_state(NULL, STACKTRAIL_SUPPORTS_THREADS,
                                        error_callback_create, NULL);
  failed = !stacktrail_dwarf_add(dwarf_state, base_address, &sections, 0, NULL,
                                 error_callback, NULL, &fileline_fn, NULL);
  if (!failed) {
    fileline_fn(dwarf_state, 0x1004, filename_callback, error_callback, got_r);
    fileline_fn(dwarf_state, 0x1014, filename_callback, error_callback, got_m);
  }
  if (count != 0 || strcmp(got_r, want_r) != 0 || strcmp(got_m, want_m) != 0) {
    fprintf(stderr,
            "test_file_names: got \"%s\" and \"%s\", want \"%s\" and \"%s\"\n",
            got_r, got_m, want_r, want_m);
    failed = 1;
  }

  (void)snprintf(test, sizeof test, "unittest DWARF %d file names in %s",
                 version, comp_dir);
  check_that(test, !failed);

  return failures;
}

// The address of the only symbol that fake_syminfo knows.

#define FAKE_SYMBOL_PC 0x2000

// A syminfo function that knows one symbol.

static int fake_syminfo(struct stacktrail_state *fake_state, uintptr_t pc,
                        stacktrail_syminfo_callback callback,
                        stacktrail_error_callback fake_error_callback
                            ATTRIBUTE_UNUSED,
                        void *data) {
  struct stacktrail_moredata md;

  if (fake_state->moredata) {
    memset(&md, 0, sizeof md);
    md.stacktrail_version = STACKTRAIL_MOREDATA_VERSION;
    md.stacktrail_data = data;
    data = &md;
  }
  if (pc == FAKE_SYMBOL_PC) {
    callback(data, pc, "fake_symbol", pc, 1);
  } else {
    callback(data, pc, NULL, 0, 0);
  }
  return 1;
}

// A syminfo function for a program without a symbol table.

static int fake_nosyms(struct stacktrail_state *fake_state ATTRIBUTE_UNUSED,
                       uintptr_t pc ATTRIBUTE_UNUSED,
                       stacktrail_syminfo_callback callback ATTRIBUTE_UNUSED,
                       stacktrail_error_callback fake_error_callback,
                       void *data) {
  fake_error_callback(data, "no symbol table", -1);
  return 0;
}

// Callback for test_symbol_fallback: save a copy of the function name.

static int symname_callback(void *vdata, uintptr_t pc ATTRIBUTE_UNUSED,
                            const char *filename ATTRIBUTE_UNUSED,
                            int lineno ATTRIBUTE_UNUSED, const char *function) {
  snprintf((char *)vdata, 64, "%s", function == NULL ? "NULL" : function);
  return 0;
}

// The same for a state that passes additional data.

static int symname_callback_moredata(void *vdata, uintptr_t pc,
                                     const char *filename, int lineno,
                                     const char *function) {
  struct stacktrail_moredata *md = (struct stacktrail_moredata *)vdata;

  return symname_callback(md->stacktrail_data, pc, filename, lineno, function);
}

// Look up PC in a state that has debug info, but none for PC.  The function
// name must come from SYMINFO_FN.

static int test_symbol_fallback(const char *name, int moredata,
                                syminfo syminfo_fn, uintptr_t pc,
                                const char *want) {
  struct dwarf_sections sections;
  struct stacktrail_base_address base_address;
  struct stacktrail_state *dwarf_state;
  fileline fileline_fn;
  char got[64];
  char test[64];
  int failed;

  memset(&sections, 0, sizeof sections);
  memset(&base_address, 0, sizeof base_address);
  count = 0;
  got[0] = '\0';
  dwarf_state = stacktrail_create_state(
      NULL,
      (STACKTRAIL_SUPPORTS_THREADS | (moredata ? STACKTRAIL_FLAG_MOREDATA : 0)),
      error_callback_create, NULL);
  dwarf_state->syminfo_fn = syminfo_fn;
  failed = !stacktrail_dwarf_add(dwarf_state, base_address, &sections, 0, NULL,
                                 error_callback, NULL, &fileline_fn, NULL);
  if (!failed) {
    fileline_fn(dwarf_state, pc,
                moredata ? symname_callback_moredata : symname_callback,
                error_callback, got);
  }
  if (count != 0 || strcmp(got, want) != 0) {
    fprintf(stderr,
            "test_symbol_fallback: got \"%s\" and %u errors, want \"%s\"\n",
            got, count, want);
    failed = 1;
  }

  (void)snprintf(test, sizeof test, "unittest symbol table fallback, %s%s",
                 name, moredata ? " moredata" : "");
  check_that(test, !failed);

  return failures;
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: internal functions on data built by hand: releasing
  //   an empty vector, freeing NULL, the DWARF reader for file names with
  //   ".." and relative directories in versions 4 and 5, and the fallback
  //   to the symbol table for code without debug information.
  // Success criteria: no error is reported, and the names are exactly the
  //   ones expected for each case.
  // Why it matters: compilers rarely produce these cases, so the
  //   backtrace of a real program does not cover them.
  int i;

  state = stacktrail_create_state(argv[0], STACKTRAIL_SUPPORTS_THREADS,
                                  error_callback_create, NULL);

  test_vector_release();
  test_free_null();
  test_file_names(4, "/build", "/build/../sub/r.c", "/build/m.c");
  test_file_names(5, "/build", "/build/../sub/r.c", "/build/m.c");
  test_file_names(4, ".", "../sub/r.c", "./m.c");
  test_file_names(5, ".", "../sub/r.c", "./m.c");
  for (i = 0; i < 2; ++i) {
    test_symbol_fallback("symbol", i, fake_syminfo, FAKE_SYMBOL_PC,
                         "fake_symbol");
    test_symbol_fallback("no symbol", i, fake_syminfo, FAKE_SYMBOL_PC + 1,
                         "NULL");
    test_symbol_fallback("no symbol table", i, fake_nosyms, FAKE_SYMBOL_PC,
                         "NULL");
    test_symbol_fallback("no function", i, NULL, FAKE_SYMBOL_PC, "NULL");
  }

  exit(failures ? EXIT_FAILURE : EXIT_SUCCESS);
}
