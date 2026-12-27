// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// DWARF sections of a small unit that a test builds in memory, in the
// versions and encodings that compilers rarely or never produce.

#pragma once

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/testing/object_file.h>

#include <stdint.h>

// Forms that a test chooses by number (DWARF 5, table 7.6).
enum {
  FORM_ADDR = 0x01,
  FORM_BLOCK2 = 0x03,
  FORM_BLOCK4 = 0x04,
  FORM_DATA2 = 0x05,
  FORM_DATA4 = 0x06,
  FORM_DATA8 = 0x07,
  FORM_STRING = 0x08,
  FORM_BLOCK = 0x09,
  FORM_BLOCK1 = 0x0a,
  FORM_DATA1 = 0x0b,
  FORM_FLAG = 0x0c,
  FORM_SDATA = 0x0d,
  FORM_STRP = 0x0e,
  FORM_UDATA = 0x0f,
  FORM_REF_ADDR = 0x10,
  FORM_REF1 = 0x11,
  FORM_REF2 = 0x12,
  FORM_REF4 = 0x13,
  FORM_REF8 = 0x14,
  FORM_REF_UDATA = 0x15,
  FORM_INDIRECT = 0x16,
  FORM_SEC_OFFSET = 0x17,
  FORM_EXPRLOC = 0x18,
  FORM_FLAG_PRESENT = 0x19,
  FORM_STRX = 0x1a,
  FORM_ADDRX = 0x1b,
  FORM_REF_SUP4 = 0x1c,
  FORM_STRP_SUP = 0x1d,
  FORM_DATA16 = 0x1e,
  FORM_LINE_STRP = 0x1f,
  FORM_REF_SIG8 = 0x20,
  FORM_IMPLICIT_CONST = 0x21,
  FORM_LOCLISTX = 0x22,
  FORM_RNGLISTX = 0x23,
  FORM_REF_SUP8 = 0x24,
  FORM_STRX1 = 0x25,
  FORM_STRX2 = 0x26,
  FORM_STRX3 = 0x27,
  FORM_STRX4 = 0x28,
  FORM_ADDRX1 = 0x29,
  FORM_ADDRX2 = 0x2a,
  FORM_ADDRX3 = 0x2b,
  FORM_ADDRX4 = 0x2c,
  FORM_GNU_ADDR_INDEX = 0x1f01,
  FORM_GNU_STR_INDEX = 0x1f02,
  FORM_GNU_REF_ALT = 0x1f20,
  FORM_GNU_STRP_ALT = 0x1f21,
};

// Entries of a range list (DWARF 5, table 7.30); RANGES_V4 is a list in
// .debug_ranges.
enum {
  RANGE_NONE = -1,
  RANGE_STARTX_ENDX = 0x02,
  RANGE_STARTX_LENGTH = 0x03,
  RANGE_OFFSET_PAIR = 0x04,
  RANGE_BASE_ADDRESS = 0x05,
  RANGE_START_END = 0x06,
  RANGE_START_LENGTH = 0x07,
  RANGE_BASE_ADDRESSX = 0x01,
  RANGES_V4 = 0x100,
  RANGES_UNIT_BASE =
      0x101,  // Offsets from the start of the unit, also for the unit.
};

// The opcode that advances the address in the line table.
enum {
  ADVANCE_PC,
  ADVANCE_SPECIAL,
  ADVANCE_CONST_ADD_PC,  // As far as it goes, then ADVANCE_PC.
  ADVANCE_FIXED_PC,
};

enum { UNIT_GAP = 0x7f };

struct unit_options {
  int version;
  int is_dwarf64;
  int with_dwarf32_lines;  // Although the unit is in the 64-bit format.
  size_t address_size;
  uint64_t start;  // Of the unit, its function and its lines.
  uint64_t size;
  const char *name;
  unsigned string_form;
  unsigned address_form;
  unsigned reference_form;
  int ranges;
  // Attributes that the reader skips, in every form, and opcodes without an
  // effect on the lines.
  int with_unused;
  // The line table starts this many bytes behind the start.
  unsigned first_line;
  // The sections and the offset of "inner" for the forms that refer to
  // another file: FORM_GNU_STRP_ALT, FORM_STRP_SUP, FORM_GNU_REF_ALT.
  struct dwarf_unit_sections *alternate;
  uint64_t alternate_inner;
  // The line table begins with the lines of a function of this size that the
  // linker discarded, at address 0.
  unsigned discarded_size;
  // "inner" has a linkage name of its own in front of its line.
  int with_linkage_name;
  int without_function;  // "outer" has no address, so no code is its own.
  int without_lines;     // The unit does not refer to its line table.
  // Line 13 is in "/build/include/defined.c", which the line program defines.
  // From version 5 on, the opcode does not exist any more.
  int with_defined_file;
  // This many rows of the line table are at the start; line 10 is the last.
  int first_rows;
  int advance;
  // The length of an instruction and its number of operations; 0 means 1.
  // Before version 4, there is only one operation. With several, the first row
  // is not at the first operation.
  unsigned instruction_length;
  unsigned operations;
  // The line program sets the address again inside an instruction, which
  // begins a new one.  For more than 2 operations.
  int with_second_address;
  // Line 13 is in a sequence of its own.
  int with_two_sequences;
  // The lines end this many bytes before the end.
  unsigned unlined_size;
  // The ranges that are as long as the unit leave out one byte at UNIT_GAP.
  // For the range lists of version 4.
  int with_gap;
  // Those ranges begin with one from address 0 to the start of the unit: what
  // is left of a function of that size that the linker discarded.
  int with_discarded_range;
};

struct dwarf_unit_sections {
  struct object_file data[DEBUG_MAX];
};

// The options of a plain unit "unit.c" at START.
extern struct unit_options plain_unit(int version, uint64_t start);

// Append a unit to SECTIONS. It has the function "outer" in "/build/<name>"
// for the whole unit; line 10 is at its start, and line 13 at 0x30. At 0x20
// there is line 5 of "inner" in "/build/include/inline.h", which is inlined
// at line 12. Returns the offset of the entry of "inner".
extern uint64_t add_unit(struct dwarf_unit_sections *sections,
                         const struct unit_options *options);

// Append a type unit of version 5 without content; the reader skips it.
extern void add_type_unit(struct dwarf_unit_sections *sections);

// Set the byte order of all sections, before the first unit.
extern void set_big_endian(struct dwarf_unit_sections *sections, int is_big);

// Check the frames at the offsets above in RESULT of an address.
extern void check_plain_line(const char *test, const struct lookup *result);
extern void check_inlined_line(const char *test, const struct lookup *result);

// Append the sections to FILE and set OFFSETS to where they are.
extern void put_debug_sections(struct object_file *file,
                               const struct dwarf_unit_sections *sections,
                               size_t offsets[DEBUG_MAX]);
