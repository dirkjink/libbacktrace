// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/testing/dwarf_unit.h>
#include <libstacktrail/testing/instrumented_alloc.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { START = 0x1000, INLINED = START + 0x24 };

// Read the units of SECTIONS, which stay in use, into DWARF_STATE. The other
// file of the debug information, ALTERNATE, may be null.
static int read_into(struct stacktrail_state *dwarf_state,
                     const struct dwarf_unit_sections *sections,
                     const struct dwarf_unit_sections *alternate, int is_big,
                     struct lookup *result) {
  const struct dwarf_unit_sections *const all[] = {alternate, sections};
  struct stacktrail_base_address base_address;
  struct dwarf_data *alternate_data = NULL;
  fileline fileline_fn = NULL;

  memset(&base_address, 0, sizeof base_address);
  for (size_t i = 0; i < 2; ++i) {
    struct dwarf_sections data;

    if (all[i] == NULL) {
      continue;
    }
    for (size_t j = 0; j < (size_t)DEBUG_MAX; ++j) {
      data.data[j] = all[i]->data[j].data;
      data.size[j] = all[i]->data[j].size;
    }
    if (!stacktrail_dwarf_add(dwarf_state, base_address, &data, is_big,
                              i == 1 ? alternate_data : NULL, lookup_on_error,
                              result, &fileline_fn,
                              i == 0 ? &alternate_data : NULL)) {
      return 0;
    }
  }
  dwarf_state->fileline_fn = fileline_fn;
  return 1;
}

static struct stacktrail_state *read_units(
    const struct dwarf_unit_sections *sections,
    const struct dwarf_unit_sections *alternate, int is_big, int flags,
    struct lookup *result) {
  struct stacktrail_state *const dwarf_state =
      stacktrail_create_state(NULL, flags, lookup_on_error, result);

  return dwarf_state != NULL &&
                 read_into(dwarf_state, sections, alternate, is_big, result)
             ? dwarf_state
             : NULL;
}

static struct lookup look_up(const struct dwarf_unit_sections *sections,
                             const struct dwarf_unit_sections *alternate,
                             int is_big, uintptr_t address) {
  struct lookup result;
  struct stacktrail_state *dwarf_state;

  memset(&result, 0, sizeof result);
  dwarf_state = read_units(sections, alternate, is_big, 0, &result);
  if (dwarf_state != NULL) {
    (void)stacktrail_pcinfo(dwarf_state, address, lookup_on_frame,
                            lookup_on_error, &result);
  }
  return result;
}

static void check_unit(const char *test, const struct unit_options *options,
                       int is_big) {
  static struct dwarf_unit_sections sections;
  struct lookup result;

  memset(&sections, 0, sizeof sections);
  set_big_endian(&sections, is_big);
  (void)add_unit(&sections, options);
  result = look_up(&sections, NULL, is_big, START + 4);
  check_plain_line(test, &result);
  result = look_up(&sections, NULL, is_big, INLINED);
  check_inlined_line(test, &result);
  result = look_up(&sections, NULL, is_big, START + 0x34);
  check_frame(test, &result, 0, 1, "/build/unit.c", 13, "outer");
  result = look_up(&sections, NULL, is_big, START + 0x100);
  check_frame(test, &result, 0, 1, "", 0, "");
}

static void test_versions(void) {
  char test[64];

  for (int version = 2; version <= 5; ++version) {
    for (int i = 0; i < 16; ++i) {
      struct unit_options options = plain_unit(version, START);
      const int is_big = i & 1;

      options.is_dwarf64 = (i & 2) != 0;
      options.address_size = (i & 4) != 0 ? 4 : sizeof(void *);
      options.with_unused = (i & 8) != 0;
      (void)snprintf(test, sizeof test, "version %d, variant %d", version, i);
      check_unit(test, &options, is_big);
    }
  }
}

static void test_line_table_format(void) {
  for (int version = 2; version <= 5; ++version) {
    struct unit_options options = plain_unit(version, START);

    options.is_dwarf64 = 1;
    options.with_dwarf32_lines = 1;
    check_unit("64-bit unit with a 32-bit line table", &options, 0);
  }
}

// Every opcode that advances the address, and instructions that are longer or
// have several operations, as those of VLIW processors.
static void test_advances(void) {
  static const unsigned lengths[] = {1, 4, 16, 16};
  static const unsigned operations[] = {1, 1, 1, 3};
  char test[64];

  for (int version = 2; version <= 5; ++version) {
    for (int advance = ADVANCE_PC; advance <= ADVANCE_FIXED_PC; ++advance) {
      for (size_t i = 0; i < sizeof lengths / sizeof lengths[0]; ++i) {
        struct unit_options options = plain_unit(version, START);

        if (version < 4 && operations[i] > 1) {
          continue;
        }
        options.advance = advance;
        options.instruction_length = lengths[i];
        options.operations = operations[i];
        (void)snprintf(test, sizeof test,
                       "version %d, opcode %d, length %u, %u operations",
                       version, advance, lengths[i], operations[i]);
        check_unit(test, &options, 0);
        options.with_second_address = operations[i] > 1;
        check_unit("an address begins a new instruction", &options, 0);
      }
    }
  }
}

// Small processors have such addresses.
static void test_address_sizes(void) {
  static struct dwarf_unit_sections sections;
  struct unit_options options;
  struct lookup result;

  for (int version = 2; version <= 5; ++version) {
    options = plain_unit(version, START);
    options.address_size = 2;
    check_unit("addresses of 2 bytes", &options, version & 1);
    options.ranges = version < 5 ? RANGES_V4 : RANGE_START_END;
    check_unit("range list with addresses of 2 bytes", &options, 0);

    options = plain_unit(version, 0x10);
    options.address_size = 1;
    options.size = 0x40;
    for (int i = 0; i < 2; ++i) {
      memset(&sections, 0, sizeof sections);
      (void)add_unit(&sections, &options);
      result = look_up(&sections, NULL, 0, 0x14);
      check_plain_line("addresses of 1 byte", &result);
      result = look_up(&sections, NULL, 0, 0x34);
      check_inlined_line("addresses of 1 byte", &result);
      options.ranges = version < 5 ? RANGES_V4 : RANGE_START_END;
    }

    options = plain_unit(version, START);
    options.address_size = 3;
    memset(&sections, 0, sizeof sections);
    (void)add_unit(&sections, &options);
    result = look_up(&sections, NULL, 0, START + 4);
    check_that(
        "addresses of 3 bytes",
        result.errors > 0 && strstr(result.message, "address size") != NULL);
  }
}

// Numbers of variable length with more than 64 bits, in the abbreviations: a
// name of an attribute, and a value of FORM_IMPLICIT_CONST.
static void test_long_numbers(void) {
  static const struct {
    const char *message;
    unsigned form;
  } cases[] = {{"LEB128 overflows", 0},
               {"signed LEB128 overflows", FORM_IMPLICIT_CONST}};
  static struct dwarf_unit_sections sections;

  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
    const struct unit_options options = plain_unit(5, START);
    struct object_file *abbrev = &sections.data[DEBUG_ABBREV];
    struct lookup result;

    memset(&sections, 0, sizeof sections);
    (void)add_unit(&sections, &options);
    abbrev->size = 0;
    object_file_put(abbrev, 1, 1);     // number
    object_file_put(abbrev, 0x11, 1);  // DW_TAG_compile_unit
    object_file_put(abbrev, 0, 1);     // no children
    if (cases[i].form != 0) {
      object_file_put(abbrev, 0x03, 1);  // DW_AT_name
      object_file_put(abbrev, cases[i].form, 1);
    }
    for (int j = 0; j < 12; ++j) {
      object_file_put(abbrev, 0x80, 1);
    }
    object_file_put(abbrev, 0, 8);
    result = look_up(&sections, NULL, 0, START + 4);
    check_that("number with more than 64 bits",
               result.errors > 0 && strncmp(result.message, cases[i].message,
                                            strlen(cases[i].message)) == 0);
  }
}

// References to a type unit and to an offset that no unit has.
static void test_missing_references(void) {
  static struct dwarf_unit_sections sections;
  static struct dwarf_unit_sections alternate;

  for (int i = 0; i < 2; ++i) {
    struct unit_options options = plain_unit(4, START + 0x1000);
    struct lookup result;

    memset(&sections, 0, sizeof sections);
    memset(&alternate, 0, sizeof alternate);
    (void)add_unit(&alternate, &options);
    options.start = START;
    options.alternate = &alternate;
    options.alternate_inner = 0x100000;
    options.reference_form = i == 0 ? FORM_REF_SIG8 : FORM_GNU_REF_ALT;
    (void)add_unit(&sections, &options);
    result = look_up(&sections, &alternate, 0, INLINED);
    check_frame("the inlined function has no name", &result, 0, 1,
                "/build/include/inline.h", 5, "outer");
    result = look_up(&sections, &alternate, 0, START + 4);
    check_plain_line("next to a missing reference", &result);
  }
}

static void test_forms(void) {
  static const unsigned references[] = {FORM_REF1,      FORM_REF2,
                                        FORM_REF4,      FORM_REF8,
                                        FORM_REF_UDATA, FORM_REF_ADDR};
  static const unsigned strings[] = {FORM_STRP,  FORM_LINE_STRP, FORM_STRX,
                                     FORM_STRX1, FORM_STRX2,     FORM_STRX3,
                                     FORM_STRX4};
  static const unsigned addresses[] = {FORM_ADDRX, FORM_ADDRX1, FORM_ADDRX2,
                                       FORM_ADDRX3, FORM_ADDRX4};
  static const int ranges[] = {RANGE_STARTX_ENDX,   RANGE_STARTX_LENGTH,
                               RANGE_BASE_ADDRESSX, RANGE_BASE_ADDRESS,
                               RANGE_START_END,     RANGE_START_LENGTH};
  struct unit_options options;

  for (size_t i = 0; i < sizeof references / sizeof references[0]; ++i) {
    options = plain_unit(4, START);
    options.reference_form = references[i];
    check_unit("form of a reference", &options, 0);
  }
  for (size_t i = 0; i < sizeof strings / sizeof strings[0]; ++i) {
    options = plain_unit(5, START);
    options.string_form = strings[i];
    check_unit("form of a string", &options, 0);
    check_unit("form of a string, big-endian", &options, 1);
  }
  for (size_t i = 0; i < sizeof addresses / sizeof addresses[0]; ++i) {
    options = plain_unit(5, START);
    options.address_form = addresses[i];
    check_unit("form of an address", &options, 0);
  }
  for (size_t i = 0; i < sizeof ranges / sizeof ranges[0]; ++i) {
    options = plain_unit(5, START);
    options.ranges = ranges[i];
    check_unit("kind of a range list", &options, 0);
  }
  options = plain_unit(4, START);
  options.ranges = RANGES_V4;
  check_unit("range list of version 4", &options, 0);
  options.ranges = RANGES_UNIT_BASE;
  check_unit("range list of version 4 without a base", &options, 0);
  options = plain_unit(5, START);
  options.ranges = RANGES_UNIT_BASE;
  check_unit("range list without a base", &options, 0);
  options.address_form = FORM_ADDRX;
  check_unit("range list without a base, by index", &options, 0);
}

static void test_alternate_file(void) {
  static const unsigned strings[] = {FORM_GNU_STRP_ALT, FORM_STRP_SUP};
  static struct dwarf_unit_sections sections;
  static struct dwarf_unit_sections alternate;

  for (size_t i = 0; i < sizeof strings / sizeof strings[0]; ++i) {
    struct unit_options options = plain_unit(4, START + 0x1000);
    struct lookup result;

    memset(&sections, 0, sizeof sections);
    memset(&alternate, 0, sizeof alternate);
    options.alternate_inner = add_unit(&alternate, &options);
    options.start = START;
    options.alternate = &alternate;
    options.string_form = strings[i];
    options.reference_form = FORM_GNU_REF_ALT;
    (void)add_unit(&sections, &options);
    result = look_up(&sections, &alternate, 0, INLINED);
    check_inlined_line("names in another file", &result);
  }
}

// The other file has the right build ID, but no unit for the reference.
static void test_alternate_file_without_units(void) {
  static struct dwarf_unit_sections sections;
  static struct dwarf_unit_sections alternate;
  struct unit_options options = plain_unit(4, START);
  struct lookup result;

  memset(&sections, 0, sizeof sections);
  memset(&alternate, 0, sizeof alternate);
  (void)object_file_put_string(&alternate.data[DEBUG_STR], "text");
  options.reference_form = FORM_GNU_REF_ALT;
  options.alternate_inner = 11;
  (void)add_unit(&sections, &options);
  result = look_up(&sections, &alternate, 0, INLINED);
  check_that("reference into a file without units",
             result.calls == 1 && result.frames[0].line == 5 &&
                 strcmp(result.frames[0].function, "outer") == 0);
}

static void test_nested_units(void) {
  static struct dwarf_unit_sections sections;
  struct unit_options options = plain_unit(4, START);
  struct lookup result;

  memset(&sections, 0, sizeof sections);
  options.name = "large.c";
  options.size = 0x1000;
  (void)add_unit(&sections, &options);
  options = plain_unit(4, START);
  options.name = "same_start.c";
  (void)add_unit(&sections, &options);
  options = plain_unit(4, START + 0x400);
  options.name = "inside.c";
  (void)add_unit(&sections, &options);
  options = plain_unit(4, START + 0x2000);
  options.name = "late_lines.c";
  options.first_line = 0x40;
  (void)add_unit(&sections, &options);

  result = look_up(&sections, NULL, 0, START + 4);
  check_frame("unit with the same start", &result, 0, 1, "/build/same_start.c",
              10, "outer");
  result = look_up(&sections, NULL, 0, START + 0x200);
  check_frame("large unit before the inner one", &result, 0, 1,
              "/build/large.c", 13, "outer");
  result = look_up(&sections, NULL, 0, START + 0x404);
  check_frame("unit inside", &result, 0, 1, "/build/inside.c", 10, "outer");
  result = look_up(&sections, NULL, 0, START + 0x800);
  check_frame("large unit behind the inner one", &result, 0, 1,
              "/build/large.c", 13, "outer");
  result = look_up(&sections, NULL, 0, START + 0x2004);
  check_frame("start of a unit without lines", &result, 0, 1,
              "/build/late_lines.c", 0, "");
}

static void test_type_unit(void) {
  static struct dwarf_unit_sections sections;
  struct unit_options options = plain_unit(5, START);
  struct lookup result;

  memset(&sections, 0, sizeof sections);
  add_type_unit(&sections);
  options.reference_form = FORM_REF_ADDR;
  (void)add_unit(&sections, &options);
  result = look_up(&sections, NULL, 0, INLINED);
  check_inlined_line("reference behind a type unit", &result);
}

static void test_discarded_function(void) {
  static struct dwarf_unit_sections sections;
  struct unit_options options = plain_unit(4, START);
  struct lookup result;

  memset(&sections, 0, sizeof sections);
  options.discarded_size = START + 2;
  (void)add_unit(&sections, &options);
  result = look_up(&sections, NULL, 0, START + 4);
  check_plain_line("lines of a discarded function", &result);
}

// What the linker leaves of a discarded function starts at address 0. In a
// running program, there is no code; a single file can have some.
static void test_discarded_range(void) {
  static struct dwarf_unit_sections sections;
  struct unit_options options = plain_unit(4, START);
  struct lookup result;
  struct stacktrail_state *file_state;

  options.ranges = RANGES_UNIT_BASE;
  options.with_discarded_range = 1;
  // The code begins where the discarded range ends.
  check_unit("code behind a discarded range", &options, 0);

  memset(&sections, 0, sizeof sections);
  (void)add_unit(&sections, &options);
  result = look_up(&sections, NULL, 0, 4);
  check_frame("no unit at address 0", &result, 0, 1, "", 0, "");

  memset(&result, 0, sizeof result);
  file_state = stacktrail_create_state("file", STACKTRAIL_FLAG_FILE_ONLY,
                                       lookup_on_error, &result);
  if (file_state != NULL &&
      read_into(file_state, &sections, NULL, 0, &result)) {
    (void)stacktrail_pcinfo(file_state, 4, lookup_on_frame, lookup_on_error,
                            &result);
  }
  // The unit has no lines there.
  check_frame("a single file can have code at address 0", &result, 0, 1,
              "/build/unit.c", 0, "");
}

// The line of the declaration in the first frame with STACKTRAIL_FLAG_MOREDATA.
static int first_decl_line;

static void test_missing_lines(void) {
  static struct dwarf_unit_sections sections;
  struct unit_options options = plain_unit(4, START);
  struct lookup result;

  memset(&sections, 0, sizeof sections);
  (void)add_unit(&sections, &options);
  options.start = START + 0x1000;
  options.without_lines = 1;
  (void)add_unit(&sections, &options);
  result = look_up(&sections, NULL, 0, START + 0x1004);
  check_frame("unit without a line table", &result, 0, 1, "", 0, "");

  // The same inside a unit that has lines.
  options = plain_unit(4, START + 0x800);
  options.name = "large.c";
  options.size = 0x1000;
  (void)add_unit(&sections, &options);
  result = look_up(&sections, NULL, 0, START + 0x1004);
  check_frame("first lookup in a better unit", &result, 0, 1, "/build/large.c",
              13, "outer");
}

static int symbol_of_unit(
    struct stacktrail_state *dwarf_state ATTRIBUTE_UNUSED, uintptr_t address,
    stacktrail_syminfo_callback callback,
    stacktrail_error_callback error_callback ATTRIBUTE_UNUSED, void *data) {
  callback(data, address, "symbol", START, 0x100);
  return 1;
}

// Units that lack a part, in a program with a symbol table.
static void test_symbol_names(void) {
  static struct dwarf_unit_sections sections;

  for (int i = 0; i < 4; ++i) {
    struct unit_options options = plain_unit(4, START);
    struct stacktrail_state *dwarf_state;
    struct lookup result;

    memset(&sections, 0, sizeof sections);
    memset(&result, 0, sizeof result);
    options.without_lines = i == 0;
    options.first_line = i == 1 ? 8 : 0;
    options.without_function = i == 2;
    (void)add_unit(&sections, &options);
    dwarf_state = read_units(&sections, NULL, 0, 0, &result);
    assert(dwarf_state != NULL);
    dwarf_state->syminfo_fn = symbol_of_unit;
    (void)stacktrail_pcinfo(dwarf_state, START + 4, lookup_on_frame,
                            lookup_on_error, &result);
    if (i == 0) {
      check_frame("symbol, no line table", &result, 0, 1, "", 0, "symbol");
    } else if (i == 1) {
      check_frame("symbol, no line for the address", &result, 0, 1,
                  "/build/unit.c", 0, "symbol");
    } else if (i == 2) {
      check_frame("symbol, no function", &result, 0, 1, "/build/unit.c", 10,
                  "symbol");
    } else {
      check_plain_line("no symbol for a complete unit", &result);
    }
  }
}

// A unit that cannot be read costs the others nothing, and is reported once.
static void test_unusable_units(void) {
  static struct dwarf_unit_sections sections;
  enum { UNITS = 4, DISTANCE = 0x1000 };

  // The version; the offset of the abbreviations, which is behind them.
  for (int kind = 0; kind <= 1; ++kind) {
    const char *const message =
        kind == 0 ? "unrecognized DWARF version" : "abbrev";

    // The bits are the units with a mistake.
    for (unsigned int mistakes = 1; mistakes < 1U << UNITS; ++mistakes) {
      struct unit_options options = plain_unit(4, START);

      memset(&sections, 0, sizeof sections);
      for (unsigned int i = 0; i < UNITS; ++i) {
        const size_t unit = sections.data[DEBUG_INFO].size;

        options.start = START + ((uint64_t)i * DISTANCE);
        (void)add_unit(&sections, &options);
        if ((mistakes >> i & 1) != 0) {
          object_file_set(&sections.data[DEBUG_INFO],
                          unit + (kind == 0 ? 4 : 6), kind == 0 ? 6 : 0x7fffff,
                          kind == 0 ? 2 : 4);
        }
      }
      for (unsigned int i = 0; i < UNITS; ++i) {
        const struct lookup result =
            look_up(&sections, NULL, 0, START + 4 + ((uintptr_t)i * DISTANCE));

        if ((mistakes >> i & 1) != 0) {
          check_that("no line of an unusable unit",
                     result.calls == 0 || result.frames[0].line == 0);
        } else {
          check_that("line of a unit beside an unusable one",
                     result.calls == 1 && result.frames[0].line != 0);
        }
        check_that(
            "unusable units are reported once",
            result.errors == 1 && strstr(result.message, message) != NULL);
      }
    }
  }
}

// Behind the last line of a sequence, inside the unit and its function.
static void test_end_of_lines(void) {
  static struct dwarf_unit_sections sections;

  for (int version = 2; version <= 5; ++version) {
    struct unit_options options = plain_unit(version, START);
    struct lookup result;

    options.with_two_sequences = 1;
    check_unit("sequence at the end of another one", &options, 0);

    memset(&sections, 0, sizeof sections);
    options.unlined_size = 0x40;
    (void)add_unit(&sections, &options);
    result = look_up(&sections, NULL, 0, START + 0xbf);
    check_frame("the last address with a line", &result, 0, 1, "/build/unit.c",
                13, "outer");
    result = look_up(&sections, NULL, 0, START + 0xc0);
    check_frame("no line behind a sequence", &result, 0, 1, "/build/unit.c", 0,
                "outer");
  }
}

// One byte between two ranges belongs to neither of them.
static void test_gap(void) {
  static const int ranges[] = {RANGES_V4, RANGES_UNIT_BASE};
  static struct dwarf_unit_sections sections;

  for (size_t i = 0; i < sizeof ranges / sizeof ranges[0]; ++i) {
    struct unit_options options = plain_unit(4, START);
    struct lookup result;

    options.ranges = ranges[i];
    options.with_gap = 1;
    check_unit("two ranges", &options, 0);
    memset(&sections, 0, sizeof sections);
    (void)add_unit(&sections, &options);
    result = look_up(&sections, NULL, 0, START + UNIT_GAP);
    if (ranges[i] == RANGES_UNIT_BASE) {
      check_frame("gap in a unit", &result, 0, 1, "", 0, "");
    } else {
      check_frame("gap in a function", &result, 0, 1, "/build/unit.c", 13, "");
    }
    result = look_up(&sections, NULL, 0, START + UNIT_GAP - 1);
    check_frame("before the gap", &result, 0, 1, "/build/unit.c", 13, "outer");
    result = look_up(&sections, NULL, 0, START + UNIT_GAP + 1);
    check_frame("behind the gap", &result, 0, 1, "/build/unit.c", 13, "outer");
  }
}

static void test_defined_file(void) {
  static struct dwarf_unit_sections sections;
  struct unit_options options = plain_unit(4, START);
  struct lookup result;

  memset(&sections, 0, sizeof sections);
  options.with_defined_file = 1;
  (void)add_unit(&sections, &options);
  result = look_up(&sections, NULL, 0, START + 4);
  check_plain_line("before a defined file", &result);
  result = look_up(&sections, NULL, 0, START + 0x34);
  check_frame("defined file", &result, 0, 1, "/build/include/defined.c", 13,
              "outer");
}

static int on_moredata_frame(void *data, uintptr_t pc, const char *filename,
                             int line, const char *function) {
  const struct stacktrail_moredata *more = data;
  if (((const struct lookup *)more->stacktrail_data)->calls == 0) {
    first_decl_line = more->stacktrail_decl_lineno;
  }
  return lookup_on_frame(more->stacktrail_data, pc, filename, line, function);
}

static int stop_with_7(void *data ATTRIBUTE_UNUSED,
                       uintptr_t pc ATTRIBUTE_UNUSED,
                       const char *filename ATTRIBUTE_UNUSED,
                       int line ATTRIBUTE_UNUSED,
                       const char *function ATTRIBUTE_UNUSED) {
  return 7;
}

static void test_flags(void) {
  static struct dwarf_unit_sections sections;
  static struct dwarf_unit_sections more_sections;
  struct unit_options options = plain_unit(5, START);
  struct lookup result;

  memset(&sections, 0, sizeof sections);
  memset(&more_sections, 0, sizeof more_sections);
  (void)add_unit(&sections, &options);
  options.start += 0x1000;
  (void)add_unit(&more_sections, &options);
  for (int flags = 0;
       flags <= (STACKTRAIL_FLAG_THREADED | STACKTRAIL_FLAG_MOREDATA);
       ++flags) {
    const stacktrail_full_callback callback =
        (flags & STACKTRAIL_FLAG_MOREDATA) != 0 ? on_moredata_frame
                                                : lookup_on_frame;
    struct stacktrail_state *dwarf_state;

    if ((flags & STACKTRAIL_FLAG_THREADED) != 0 &&
        !STACKTRAIL_SUPPORTS_THREADS) {
      continue;
    }
    // Two files, as a program and a shared library; the lines of the second
    // are read twice, once from the cache.
    memset(&result, 0, sizeof result);
    dwarf_state = read_units(&sections, &more_sections, 0, flags, &result);
    assert(dwarf_state != NULL);
    for (int i = 0; i < 2; ++i) {
      result.calls = 0;
      (void)stacktrail_pcinfo(dwarf_state, INLINED, callback, lookup_on_error,
                              &result);
      check_inlined_line("flags, first file", &result);
      result.calls = 0;
      (void)stacktrail_pcinfo(dwarf_state, INLINED + 0x1000, callback,
                              lookup_on_error, &result);
      check_inlined_line("flags, second file", &result);
    }
    check_that("the value of the callback comes back",
               stacktrail_pcinfo(dwarf_state, INLINED, stop_with_7,
                                 lookup_on_error, &result) == 7);
  }
}

static void test_decl_line(void) {
  static struct dwarf_unit_sections sections;

  for (int with_linkage_name = 0; with_linkage_name <= 1; ++with_linkage_name) {
    struct unit_options options = plain_unit(4, START);
    struct stacktrail_state *dwarf_state;
    struct lookup result;

    memset(&sections, 0, sizeof sections);
    memset(&result, 0, sizeof result);
    options.with_linkage_name = with_linkage_name;
    (void)add_unit(&sections, &options);
    dwarf_state =
        read_units(&sections, NULL, 0, STACKTRAIL_FLAG_MOREDATA, &result);
    assert(dwarf_state != NULL);
    first_decl_line = 0;
    (void)stacktrail_pcinfo(dwarf_state, INLINED, on_moredata_frame,
                            lookup_on_error, &result);
    check_frame("name of an inlined function", &result, 0, 2,
                "/build/include/inline.h", 5,
                with_linkage_name ? "inner_linkage" : "inner");
    check_that("line of its declaration", first_decl_line == 4);
  }
}

// Copies of SECTIONS with the exact size, so that the address sanitizer notices
// a read beyond them.
static void copy_sections(unsigned char *copies[DEBUG_MAX],
                          struct dwarf_sections *data,
                          const struct dwarf_unit_sections *sections) {
  for (size_t i = 0; i < (size_t)DEBUG_MAX; ++i) {
    const size_t size = sections->data[i].size;
    copies[i] = malloc(size == 0 ? 1 : size);
    assert(copies[i] != NULL);
    memcpy(copies[i], sections->data[i].data, size);
    data->data[i] = copies[i];
    data->size[i] = size;
  }
}

static void look_up_copy(const struct dwarf_unit_sections *sections,
                         const struct dwarf_unit_sections *alternate) {
  struct stacktrail_base_address base_address;
  struct dwarf_sections data;
  unsigned char *copies[DEBUG_MAX];
  unsigned char *alternate_copies[DEBUG_MAX] = {NULL};
  struct dwarf_data *alternate_data = NULL;
  struct lookup result;
  struct stacktrail_state *dwarf_state;
  fileline fileline_fn = NULL;
  int is_read = 1;

  memset(&base_address, 0, sizeof base_address);
  memset(&result, 0, sizeof result);
  dwarf_state = stacktrail_create_state(NULL, 0, lookup_on_error, &result);
  assert(dwarf_state != NULL);
  if (alternate != NULL) {
    copy_sections(alternate_copies, &data, alternate);
    is_read = stacktrail_dwarf_add(dwarf_state, base_address, &data, 0, NULL,
                                   lookup_on_error, &result, &fileline_fn,
                                   &alternate_data);
  }
  copy_sections(copies, &data, sections);
  if (is_read &&
      stacktrail_dwarf_add(dwarf_state, base_address, &data, 0, alternate_data,
                           lookup_on_error, &result, &fileline_fn, NULL)) {
    dwarf_state->fileline_fn = fileline_fn;
    for (uintptr_t address = START; address < START + 0x40; address += 0x18) {
      (void)stacktrail_pcinfo(dwarf_state, address, lookup_on_frame,
                              lookup_on_error, &result);
    }
  }
  for (size_t i = 0; i < (size_t)DEBUG_MAX; ++i) {
    free(copies[i]);
    free(alternate_copies[i]);
  }
}

// Cut each section of DAMAGED off and change it, at each byte, and look
// addresses of SECTIONS up. DAMAGED is SECTIONS or ALTERNATE.
static void damage_sections(struct dwarf_unit_sections *damaged,
                            const struct dwarf_unit_sections *sections,
                            const struct dwarf_unit_sections *alternate) {
  for (size_t i = 0; i < (size_t)DEBUG_MAX; ++i) {
    struct object_file *section = &damaged->data[i];
    const size_t full_size = section->size;

    for (section->size = 0; section->size < full_size; ++section->size) {
      look_up_copy(sections, alternate);
    }
    for (size_t j = 0; j < full_size; ++j) {
      const unsigned char byte = section->data[j];
      const unsigned char values[] = {0, 0xff, 0x80, (unsigned char)(byte + 1),
                                      (unsigned char)(byte ^ 0x80)};
      for (size_t k = 0; k < sizeof values; ++k) {
        section->data[j] = values[k];
        look_up_copy(sections, alternate);
      }
      section->data[j] = byte;
    }
  }
}

static void test_damage(void) {
  static struct dwarf_unit_sections sections;
  static struct dwarf_unit_sections alternate;

  for (int version = 4; version <= 5; ++version) {
    struct unit_options options = plain_unit(version, START);

    memset(&sections, 0, sizeof sections);
    options.ranges = version == 4 ? RANGES_V4 : RANGE_STARTX_LENGTH;
    options.string_form = version == 4 ? FORM_STRP : FORM_STRX1;
    options.address_form = version == 4 ? FORM_ADDR : FORM_ADDRX;
    (void)add_unit(&sections, &options);
    damage_sections(&sections, &sections, NULL);
  }
  check_that("damaged sections", 1);

  // Names and references that lead to another file, with damage in either.
  for (int version = 4; version <= 5; ++version) {
    struct unit_options options = plain_unit(version, START + 0x1000);
    struct lookup result;

    memset(&sections, 0, sizeof sections);
    memset(&alternate, 0, sizeof alternate);
    options.alternate_inner = add_unit(&alternate, &options);
    options.start = START;
    options.alternate = &alternate;
    options.string_form = version == 4 ? FORM_GNU_STRP_ALT : FORM_STRP_SUP;
    options.reference_form = FORM_GNU_REF_ALT;
    (void)add_unit(&sections, &options);
    result = look_up(&sections, &alternate, 0, INLINED);
    check_inlined_line("two files without damage", &result);
    damage_sections(&sections, &sections, &alternate);
    damage_sections(&alternate, &sections, &alternate);
  }
  check_that("damaged sections of two files", 1);
}

#ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC

static void test_failing_allocations(void) {
  static struct dwarf_unit_sections sections;
  int all_reported = 1;

  for (int version = 4; version <= 5; ++version) {
    struct unit_options options = plain_unit(version, START);
    struct lookup result;
    struct lookup full;
    uint64_t first;
    uint64_t count;

    memset(&sections, 0, sizeof sections);
    // The table of the lines is full before the line of the lookup.
    options.first_rows = 32;
    options.size = 0x1000;
    (void)add_unit(&sections, &options);
    options.start = START + 0x400;
    options.size = 0x100;
    (void)add_unit(&sections, &options);
    first = get_nr_allocs();
    full = look_up(&sections, NULL, 0, INLINED);
    check_inlined_line("no failing allocation", &full);
    count = get_nr_allocs() - first;
    for (uint64_t i = 1; i <= count; ++i) {
      set_fail_at_alloc(get_nr_allocs() + i);
      result = look_up(&sections, NULL, 0, INLINED);
      set_fail_at_alloc(0);
      all_reported &= fails_well(&result, &full, i);

      set_fail_only_at_alloc(get_nr_allocs() + i);
      result = look_up(&sections, NULL, 0, INLINED);
      set_fail_at_alloc(0);
      all_reported &= fails_well(&result, &full, i);
    }
  }
  check_that("failing allocations are reported", all_reported);
}

// Lookups with one state: each allocation of the first one fails in turn, and
// with it all that follow, then the same in a second one, and then none.
static void test_retry(int flags) {
  static struct dwarf_unit_sections sections;
  const struct unit_options options = plain_unit(4, START);
  int has_failed = 1;
  int has_lines_only = 0;

  memset(&sections, 0, sizeof sections);
  (void)add_unit(&sections, &options);
  for (uint64_t i = 1; has_failed; ++i) {
    struct lookup result;
    struct stacktrail_state *dwarf_state;
    uint64_t live;
    int line;

    memset(&result, 0, sizeof result);
    dwarf_state = read_units(&sections, NULL, 0, flags, &result);
    if (dwarf_state == NULL) {
      check_that("read the units", 0);
      return;
    }
    set_fail_at_alloc(get_nr_allocs() + i);
    (void)stacktrail_pcinfo(dwarf_state, INLINED, lookup_on_frame,
                            lookup_on_error, &result);
    has_failed = result.errors > 0;
    line = result.calls > 0 ? result.frames[0].line : 0;
    has_lines_only |= has_failed && line > 0;

    live = get_nr_live_allocs();
    memset(&result, 0, sizeof result);
    set_fail_at_alloc(get_nr_allocs() + i);
    (void)stacktrail_pcinfo(dwarf_state, INLINED, lookup_on_frame,
                            lookup_on_error, &result);
    // It can need one allocation less than the first, and then has everything.
    check_that("a second failure is reported and takes no line away",
               result.calls > 0 && result.frames[0].line == line &&
                   (result.errors > 0 ||
                    strcmp(result.frames[0].function, "inner") == 0));
    check_that("a second failure keeps no memory",
               flags == 0 || get_nr_live_allocs() == live);

    set_fail_at_alloc(0);
    memset(&result, 0, sizeof result);
    (void)stacktrail_pcinfo(dwarf_state, INLINED, lookup_on_frame,
                            lookup_on_error, &result);
    check_inlined_line("lookup after two failures", &result);
    check_that("no error after two failures", result.errors == 0);
  }
  check_that("a lookup had only the lines", has_lines_only);
}

// An error callback in place of a second thread: when an allocation of the
// first lookup fails, the other one reads the same unit without a failure.
struct second_thread {
  struct stacktrail_state *dwarf_state;
  struct lookup result;
  int has_run;
};

static void on_error_look_up(void *data, const char *message ATTRIBUTE_UNUSED,
                             int errnum ATTRIBUTE_UNUSED) {
  struct second_thread *second = data;

  if (!second->has_run) {
    second->has_run = 1;
    (void)stacktrail_pcinfo(second->dwarf_state, INLINED, lookup_on_frame,
                            lookup_on_error, &second->result);
  }
}

static int ignore_frame(void *data ATTRIBUTE_UNUSED,
                        uintptr_t pc ATTRIBUTE_UNUSED,
                        const char *filename ATTRIBUTE_UNUSED,
                        int line ATTRIBUTE_UNUSED,
                        const char *function ATTRIBUTE_UNUSED) {
  return 0;
}

static void test_failure_of_one_thread(void) {
  static struct dwarf_unit_sections sections;
  const struct unit_options options = plain_unit(4, START);
  struct second_thread second;
  int runs = 0;

  memset(&sections, 0, sizeof sections);
  (void)add_unit(&sections, &options);
  do {
    struct lookup result;

    memset(&second, 0, sizeof second);
    memset(&result, 0, sizeof result);
    second.dwarf_state =
        read_units(&sections, NULL, 0, STACKTRAIL_FLAG_THREADED, &result);
    if (second.dwarf_state == NULL) {
      check_that("read the units", 0);
      return;
    }
    set_fail_only_at_alloc(get_nr_allocs() + (uint64_t)runs + 1);
    (void)stacktrail_pcinfo(second.dwarf_state, INLINED, ignore_frame,
                            on_error_look_up, &second);
    set_fail_at_alloc(0);
    if (second.has_run) {
      ++runs;
      check_inlined_line("the thread without a failure", &second.result);
    }
    (void)stacktrail_pcinfo(second.dwarf_state, INLINED, lookup_on_frame,
                            lookup_on_error, &result);
    check_inlined_line("lookup after the failure of one thread", &result);
  } while (second.has_run);
  check_that("allocations have failed", runs > 0);
}

#endif  // defined(LIBSTACKTRAIL_TEST_FAILING_ALLOC)

int main(int argc ATTRIBUTE_UNUSED, char **argv ATTRIBUTE_UNUSED) {
  // What is tested: the DWARF reader on units that the test builds: versions
  //   2 to 5, 32-bit and 64-bit DWARF, also a 64-bit unit with a 32-bit line
  //   table, both byte orders, the opcodes that advance the address, addresses
  //   of 1, 2 and 3 bytes, numbers and references that lead nowhere, every form
  //   of a string, an address, a reference and a range list, names in another
  //   file, units inside each other, units that cannot be read next to one
  //   that can, the end of a sequence of lines, a gap between two ranges, what
  //   is left of a function that the linker discarded, and
  //   the flags of the state. Then the same units, also those in the other
  //   file, cut off or changed at each byte, and, in the variant "alloc", with
  //   each allocation failing in turn.
  // Success criteria: every lookup gives the file, line and function that the
  //   unit describes, inlined functions included; where the lines end and in
  //   the gap, there is none; a unit that cannot be read is reported and does
  //   not hide the others; damaged units end without a crash; a failing
  //   allocation is reported, and does not take away what another thread has
  //   read; the next lookup reads what is missing.
  // Why it matters: a compiler produces few of these forms, so the
  //   backtrace of a real program does not cover them.
#ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC
  test_failing_allocations();
  test_retry(0);
#  if STACKTRAIL_SUPPORTS_THREADS
  test_retry(STACKTRAIL_FLAG_THREADED);
  test_failure_of_one_thread();
#  endif
#endif
  test_versions();
  test_line_table_format();
  test_advances();
  test_address_sizes();
  test_long_numbers();
  test_forms();
  test_missing_references();
  test_alternate_file();
  test_alternate_file_without_units();
  test_nested_units();
  test_type_unit();
  test_discarded_function();
  test_discarded_range();
  test_missing_lines();
  test_symbol_names();
  test_unusable_units();
  test_defined_file();
  test_end_of_lines();
  test_gap();
  test_flags();
  test_decl_line();
  test_damage();

  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
