// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/testing/dwarf_unit.h>

#include <libstacktrail/private/platform_config.h>

#include <stdint.h>

enum {
  TAG_COMPILE_UNIT = 0x11,
  TAG_INLINED_SUBROUTINE = 0x1d,
  TAG_SUBPROGRAM = 0x2e,
  AT_NAME = 0x03,
  AT_STMT_LIST = 0x10,
  AT_LOW_PC = 0x11,
  AT_HIGH_PC = 0x12,
  AT_COMP_DIR = 0x1b,
  AT_INLINE = 0x20,
  AT_DECL_LINE = 0x3b,
  AT_ABSTRACT_ORIGIN = 0x31,
  AT_RANGES = 0x55,
  AT_CALL_FILE = 0x58,
  AT_CALL_LINE = 0x59,
  AT_LINKAGE_NAME = 0x6e,
  AT_STR_OFFSETS_BASE = 0x72,
  AT_ADDR_BASE = 0x73,
  AT_RNGLISTS_BASE = 0x74,
  AT_USER = 0x2100,  // For the vendor; the reader does not know it.
};

// Of the line table; its line_base is -5.
enum { LINE_RANGE = 14 };

struct builder {
  struct dwarf_unit_sections *out;
  const struct unit_options *options;
  size_t unit_offset;
  size_t offset_size;  // 8 in the 64-bit format, which the line table may lack.
  unsigned entries;
  size_t strings_base;
  size_t addresses_base;
  size_t ranges_base;
};

static struct object_file *section(struct builder *b, enum dwarf_section i) {
  return &b->out->data[i];
}

static void put_uleb(struct object_file *file, uint64_t value) {
  do {
    const unsigned byte = value & 0x7f;
    value >>= 7;
    object_file_put(file, byte | (value != 0 ? 0x80U : 0U), 1);
  } while (value != 0);
}

// The length field of a unit; end_length() sets it.
static size_t put_length(const struct builder *b, struct object_file *file) {
  if (b->offset_size == 8) {
    object_file_put(file, 0xffffffff, 4);
  }
  object_file_put(file, 0, b->offset_size);
  return file->size;
}

static void end_length(const struct builder *b, struct object_file *file,
                       size_t start) {
  object_file_set(file, start - b->offset_size, file->size - start,
                  b->offset_size);
}

static void begin_entry(struct builder *b, unsigned tag, int has_children) {
  struct object_file *abbrev = section(b, DEBUG_ABBREV);

  ++b->entries;
  put_uleb(section(b, DEBUG_INFO), b->entries);
  put_uleb(abbrev, b->entries);
  put_uleb(abbrev, tag);
  object_file_put(abbrev, has_children ? 1 : 0, 1);
}

static void end_attributes(struct builder *b) {
  object_file_put(section(b, DEBUG_ABBREV), 0, 2);
}

// Write FORM to the abbreviation, and the bytes of VALUE to the unit.
static void put_attribute(struct builder *b, unsigned name, unsigned form,
                          uint64_t value) {
  struct object_file *info = section(b, DEBUG_INFO);
  struct object_file *abbrev = section(b, DEBUG_ABBREV);

  put_uleb(abbrev, name);
  put_uleb(abbrev, form);
  if (form == FORM_INDIRECT) {
    form = FORM_DATA1;
    put_uleb(info, form);
  }
  switch (form) {
    case FORM_ADDR:
      object_file_put(info, value, b->options->address_size);
      break;
    case FORM_DATA1:
    case FORM_REF1:
    case FORM_FLAG:
    case FORM_STRX1:
    case FORM_ADDRX1:
      object_file_put(info, value, 1);
      break;
    case FORM_DATA2:
    case FORM_REF2:
    case FORM_STRX2:
    case FORM_ADDRX2:
      object_file_put(info, value, 2);
      break;
    case FORM_STRX3:
    case FORM_ADDRX3:
      object_file_put(info, value, 3);
      break;
    case FORM_DATA4:
    case FORM_REF4:
    case FORM_REF_SUP4:
    case FORM_STRX4:
    case FORM_ADDRX4:
      object_file_put(info, value, 4);
      break;
    case FORM_DATA8:
    case FORM_REF8:
    case FORM_REF_SIG8:
    case FORM_REF_SUP8:
      object_file_put(info, value, 8);
      break;
    case FORM_DATA16:
      object_file_put(info, value, 8);
      object_file_put(info, 0, 8);
      break;
    case FORM_REF_ADDR:
      object_file_put(
          info, value,
          b->options->version == 2 ? b->options->address_size : b->offset_size);
      break;
    case FORM_STRP:
    case FORM_LINE_STRP:
    case FORM_SEC_OFFSET:
    case FORM_STRP_SUP:
    case FORM_GNU_REF_ALT:
    case FORM_GNU_STRP_ALT:
      object_file_put(info, value, b->offset_size);
      break;
    case FORM_BLOCK1:
      object_file_put(info, 2, 1);
      object_file_put(info, value, 2);
      break;
    case FORM_BLOCK2:
      object_file_put(info, 2, 2);
      object_file_put(info, value, 2);
      break;
    case FORM_BLOCK4:
      object_file_put(info, 2, 4);
      object_file_put(info, value, 2);
      break;
    case FORM_BLOCK:
    case FORM_EXPRLOC:
      put_uleb(info, 2);
      object_file_put(info, value, 2);
      break;
    case FORM_IMPLICIT_CONST:
      put_uleb(abbrev, 1);
      break;
    case FORM_FLAG_PRESENT:
      break;
    default:  // A number of variable length.
      put_uleb(info, value);
      break;
  }
}

static void put_string_attribute(struct builder *b, unsigned name,
                                 const char *text) {
  const unsigned form = b->options->string_form;
  struct object_file *strings = section(b, DEBUG_STR);
  struct object_file *offsets = section(b, DEBUG_STR_OFFSETS);

  if (form == FORM_STRING) {
    put_uleb(section(b, DEBUG_ABBREV), name);
    put_uleb(section(b, DEBUG_ABBREV), form);
    (void)object_file_put_string(section(b, DEBUG_INFO), text);
  } else if (form == FORM_STRP) {
    put_attribute(b, name, form, object_file_put_string(strings, text));
  } else if (form == FORM_LINE_STRP) {
    put_attribute(b, name, form,
                  object_file_put_string(section(b, DEBUG_LINE_STR), text));
  } else if (form == FORM_GNU_STRP_ALT || form == FORM_STRP_SUP) {
    put_attribute(
        b, name, form,
        object_file_put_string(&b->options->alternate->data[DEBUG_STR], text));
  } else {
    const size_t index = (offsets->size - b->strings_base) / b->offset_size;
    object_file_put(offsets, object_file_put_string(strings, text),
                    b->offset_size);
    put_attribute(b, name, form, index);
  }
}

static uint64_t address_index(struct builder *b, uint64_t address) {
  struct object_file *addresses = section(b, DEBUG_ADDR);
  const size_t size = b->options->address_size;

  object_file_put(addresses, address, size);
  return ((addresses->size - b->addresses_base) / size) - 1;
}

static void put_address_attribute(struct builder *b, unsigned name,
                                  uint64_t address) {
  const unsigned form = b->options->address_form;

  put_attribute(b, name, form,
                form == FORM_ADDR ? address : address_index(b, address));
}

// The two attributes of an address range: the end is an address too, or the
// size from version 4 on.
static void put_low_high(struct builder *b, uint64_t low, uint64_t size) {
  put_address_attribute(b, AT_LOW_PC, low);
  if (b->options->version < 4 || b->options->address_form != FORM_ADDR) {
    put_address_attribute(b, AT_HIGH_PC, low + size);
  } else {
    put_attribute(b, AT_HIGH_PC, FORM_DATA4, size);
  }
}

static void put_ranges_v4(struct builder *b, uint64_t low, uint64_t size) {
  struct object_file *ranges = section(b, DEBUG_RANGES);
  const size_t width = b->options->address_size;
  uint64_t offset = 0;

  put_attribute(b, AT_RANGES, FORM_SEC_OFFSET, ranges->size);
  if (b->options->with_discarded_range && size == b->options->size) {
    object_file_put(ranges, UINT64_MAX, width);  // A base address follows.
    object_file_put(ranges, 0, width);
    object_file_put(ranges, 0, width);
    object_file_put(ranges, low, width);
    object_file_put(ranges, UINT64_MAX, width);
    object_file_put(ranges, low, width);
  }
  if (b->options->ranges != RANGES_UNIT_BASE) {
    // Not the start of the unit, so that a reader that ignores it is wrong.
    offset = 0x10;
    object_file_put(ranges, UINT64_MAX, width);  // A base address follows.
    object_file_put(ranges, low - offset, width);
  }
  object_file_put(ranges, offset, width);
  if (b->options->with_gap && size == b->options->size) {
    object_file_put(ranges, offset + UNIT_GAP, width);
    object_file_put(ranges, offset + UNIT_GAP + 1, width);
  }
  object_file_put(ranges, offset + size, width);
  object_file_put(ranges, 0, width);
  object_file_put(ranges, 0, width);
}

static void put_ranges_v5(struct builder *b, uint64_t low, uint64_t size) {
  struct object_file *ranges = section(b, DEBUG_RNGLISTS);
  const size_t width = b->options->address_size;

  put_attribute(b, AT_RANGES, FORM_RNGLISTX, 0);
  switch (b->options->ranges) {
    case RANGE_STARTX_ENDX:
      object_file_put(ranges, RANGE_STARTX_ENDX, 1);
      put_uleb(ranges, address_index(b, low));
      put_uleb(ranges, address_index(b, low + size));
      break;
    case RANGE_STARTX_LENGTH:
      object_file_put(ranges, RANGE_STARTX_LENGTH, 1);
      put_uleb(ranges, address_index(b, low));
      put_uleb(ranges, size);
      break;
    case RANGE_BASE_ADDRESSX:
      object_file_put(ranges, RANGE_BASE_ADDRESSX, 1);
      put_uleb(ranges, address_index(b, low));
      object_file_put(ranges, RANGE_OFFSET_PAIR, 1);
      put_uleb(ranges, 0);
      put_uleb(ranges, size);
      break;
    case RANGE_BASE_ADDRESS:
      object_file_put(ranges, RANGE_BASE_ADDRESS, 1);
      object_file_put(ranges, low, width);
      object_file_put(ranges, RANGE_OFFSET_PAIR, 1);
      put_uleb(ranges, 0);
      put_uleb(ranges, size);
      break;
    case RANGES_UNIT_BASE:
      object_file_put(ranges, RANGE_OFFSET_PAIR, 1);
      put_uleb(ranges, 0);
      put_uleb(ranges, size);
      break;
    case RANGE_START_END:
      object_file_put(ranges, RANGE_START_END, 1);
      object_file_put(ranges, low, width);
      object_file_put(ranges, low + size, width);
      break;
    default:
      object_file_put(ranges, RANGE_START_LENGTH, 1);
      object_file_put(ranges, low, width);
      put_uleb(ranges, size);
      break;
  }
  object_file_put(ranges, 0, 1);  // DW_RLE_end_of_list
}

static void put_range(struct builder *b, uint64_t low, uint64_t size) {
  if (b->options->ranges == RANGE_NONE) {
    put_low_high(b, low, size);
  } else if (b->options->version < 5) {
    put_ranges_v4(b, low, size);
  } else {
    put_ranges_v5(b, low, size);
  }
}

static void put_unused_attributes(struct builder *b) {
  static const unsigned forms[] = {
      FORM_BLOCK1,      FORM_BLOCK2,         FORM_BLOCK4,
      FORM_BLOCK,       FORM_DATA1,          FORM_DATA2,
      FORM_DATA4,       FORM_DATA8,          FORM_FLAG,
      FORM_SDATA,       FORM_UDATA,          FORM_REF1,
      FORM_REF2,        FORM_REF4,           FORM_REF8,
      FORM_REF_UDATA,   FORM_INDIRECT,       FORM_SEC_OFFSET,
      FORM_EXPRLOC,     FORM_FLAG_PRESENT,   FORM_REF_SUP4,
      FORM_REF_SUP8,    FORM_STRP_SUP,       FORM_REF_SIG8,
      FORM_DATA16,      FORM_GNU_ADDR_INDEX, FORM_GNU_STR_INDEX,
      FORM_GNU_REF_ALT, FORM_GNU_STRP_ALT,
  };
  for (size_t i = 0; i < sizeof forms / sizeof forms[0]; ++i) {
    put_attribute(b, AT_USER, forms[i], 1);
  }
  if (b->options->version >= 5) {
    put_attribute(b, AT_USER, FORM_IMPLICIT_CONST, 1);
    put_attribute(b, AT_USER, FORM_LOCLISTX, 1);
  }
}

// The headers of the sections that the unit refers to by an index.
static void begin_index_sections(struct builder *b) {
  struct object_file *offsets = section(b, DEBUG_STR_OFFSETS);
  struct object_file *addresses = section(b, DEBUG_ADDR);
  struct object_file *ranges = section(b, DEBUG_RNGLISTS);
  size_t start;

  if (b->options->version < 5) {
    return;
  }
  (void)put_length(b, offsets);
  object_file_put(offsets, 5, 2);
  object_file_put(offsets, 0, 2);
  b->strings_base = offsets->size;

  (void)put_length(b, addresses);
  object_file_put(addresses, 5, 2);
  object_file_put(addresses, b->options->address_size, 1);
  object_file_put(addresses, 0, 1);
  b->addresses_base = addresses->size;

  start = put_length(b, ranges);
  object_file_put(ranges, 5, 2);
  object_file_put(ranges, b->options->address_size, 1);
  object_file_put(ranges, 0, 1);
  object_file_put(ranges, 1, 4);  // One list, right behind its offset.
  b->ranges_base = ranges->size;
  object_file_put(ranges, b->offset_size, b->offset_size);
  end_length(b, ranges, start);
}

static size_t begin_unit(struct builder *b) {
  const struct unit_options *options = b->options;
  struct object_file *info = section(b, DEBUG_INFO);
  const size_t start = put_length(b, info);

  object_file_put(info, (uint64_t)options->version, 2);
  if (options->version >= 5) {
    object_file_put(info, 1, 1);  // DW_UT_compile
    object_file_put(info, options->address_size, 1);
  }
  object_file_put(info, section(b, DEBUG_ABBREV)->size, b->offset_size);
  if (options->version < 5) {
    object_file_put(info, options->address_size, 1);
  }
  return start;
}

static void put_line_paths(struct builder *b) {
  struct object_file *line = section(b, DEBUG_LINE);

  if (b->options->version < 5) {
    (void)object_file_put_string(line, "include");
    object_file_put(line, 0, 1);
    (void)object_file_put_string(line, b->options->name);
    object_file_put(line, 0, 3);
    (void)object_file_put_string(line, "inline.h");
    object_file_put(line, 1, 1);
    object_file_put(line, 0, 1);
    object_file_put(line, 0, 1);
    object_file_put(line, 0, 1);
    return;
  }
  object_file_put(line, 1, 1);  // Directories: a path.
  put_uleb(line, 1);
  put_uleb(line, FORM_STRING);
  put_uleb(line, 2);
  (void)object_file_put_string(line, "/build");
  (void)object_file_put_string(line, "include");
  object_file_put(line, 2, 1);  // Files: a path and a directory.
  put_uleb(line, 1);
  put_uleb(line, FORM_LINE_STRP);
  put_uleb(line, 2);
  put_uleb(line, FORM_UDATA);
  put_uleb(line, 3);
  for (int i = 0; i < 3; ++i) {
    object_file_put(
        line,
        object_file_put_string(section(b, DEBUG_LINE_STR),
                               i < 2 ? b->options->name : "inline.h"),
        b->offset_size);
    put_uleb(line, i < 2 ? 0 : 1);
  }
}

// Opcodes that change no line of the table.
static void put_unused_opcodes(struct object_file *line) {
  static const unsigned char opcodes[] = {
      5,  3,           // DW_LNS_set_column
      6,               // DW_LNS_negate_stmt
      7,               // DW_LNS_set_basic_block
      9,  0, 0,        // DW_LNS_fixed_advance_pc
      10,              // DW_LNS_set_prologue_end
      11,              // DW_LNS_set_epilogue_begin
      12, 1,           // DW_LNS_set_isa
      13, 1,           // an opcode that only the header describes
      0,  2, 4,    0,  // DW_LNE_set_discriminator
      0,  2, 0x80, 1,  // an extended opcode of a vendor
      0,  6, 3,    'x', 0,   0, 0, 0,     // DW_LNE_define_file "x"
      0,  7, 3,    '/', 'x', 0, 0, 0, 0,  // the same with an absolute path
  };
  object_file_put_bytes(line, opcodes, sizeof opcodes);
}

static unsigned instruction_length(const struct unit_options *options) {
  return options->instruction_length == 0 ? 1 : options->instruction_length;
}

static unsigned operations(const struct unit_options *options) {
  return options->operations == 0 ? 1 : options->operations;
}

static unsigned opcode_base(const struct unit_options *options) {
  return options->with_unused ? 14 : 13;
}

// Advance the address by SIZE bytes with the opcode of the options.
static void put_advance(struct builder *b, unsigned size) {
  const struct unit_options *options = b->options;
  struct object_file *line = section(b, DEBUG_LINE);
  unsigned left = size / instruction_length(options) * operations(options);

  if (options->advance == ADVANCE_FIXED_PC) {
    object_file_put(line, 9, 1);
    object_file_put(line, size, 2);
    return;
  }
  if (options->advance == ADVANCE_SPECIAL) {
    // A row without a change of the line, LINE_BASE.
    const unsigned most = (255 - opcode_base(options) - 5) / LINE_RANGE;

    while (left > 0) {
      const unsigned part = left < most ? left : most;

      object_file_put(line, opcode_base(options) + 5 + (part * LINE_RANGE), 1);
      left -= part;
    }
    return;
  }
  if (options->advance == ADVANCE_CONST_ADD_PC) {
    const unsigned part = (255 - opcode_base(options)) / LINE_RANGE;

    for (; left >= part; left -= part) {
      object_file_put(line, 8, 1);
    }
  }
  object_file_put(line, 2, 1);
  put_uleb(line, left);
}

static void put_row(struct builder *b, unsigned file, unsigned advance,
                    int line_advance) {
  struct object_file *line = section(b, DEBUG_LINE);

  object_file_put(line, 4, 1);  // DW_LNS_set_file
  put_uleb(line, file);
  put_advance(b, advance);
  object_file_put(line, 3, 1);  // DW_LNS_advance_line
  object_file_put(line, (unsigned)line_advance & 0x7fU, 1);
  object_file_put(line, 1, 1);  // DW_LNS_copy
}

static void put_set_address(struct builder *b, uint64_t address) {
  struct object_file *line = section(b, DEBUG_LINE);

  object_file_put(line, 0, 1);
  put_uleb(line, b->options->address_size + 1);
  object_file_put(line, 2, 1);  // DW_LNE_set_address
  object_file_put(line, address, b->options->address_size);
}

static void put_end_sequence(struct object_file *line) {
  object_file_put(line, 0, 1);
  object_file_put(line, 1, 1);
  object_file_put(line, 1, 1);  // DW_LNE_end_sequence
}

static void put_line_table(struct builder *b) {
  static const unsigned char lengths[] = {0, 1, 1, 1, 1, 0, 0, 0, 1, 0, 0, 1};
  const struct unit_options *options = b->options;
  struct object_file *line = section(b, DEBUG_LINE);
  const size_t start = put_length(b, line);
  size_t header;

  object_file_put(line, (uint64_t)options->version, 2);
  if (options->version >= 5) {
    object_file_put(line, options->address_size, 1);
    object_file_put(line, 0, 1);
  }
  object_file_put(line, 0, b->offset_size);
  header = line->size;
  object_file_put(line, instruction_length(options), 1);
  if (options->version >= 4) {
    object_file_put(line, operations(options), 1);
  }
  object_file_put(line, 1, 1);     // default_is_stmt
  object_file_put(line, 0xfb, 1);  // line_base: -5
  object_file_put(line, LINE_RANGE, 1);
  object_file_put(line, opcode_base(options), 1);
  object_file_put_bytes(line, lengths, sizeof lengths);
  if (options->with_unused) {
    object_file_put(line, 1, 1);
  }
  put_line_paths(b);
  end_length(b, line, header);

  if (options->discarded_size != 0) {
    put_set_address(b, 0);
    put_row(b, 2, 0, 1);
    put_row(b, 2, options->discarded_size, 1);
    put_end_sequence(line);
  }
  put_set_address(b, options->start + options->first_line);
  if (options->with_unused) {
    put_unused_opcodes(line);
  }
  if (operations(options) > 1) {
    object_file_put(line, 2, 1);
    put_uleb(line, options->with_second_address ? 2 : 1);
  }
  if (options->with_second_address) {
    put_set_address(b, options->start + options->first_line);
    object_file_put(line, 2, 1);
    put_uleb(line, 2);
  }
  put_row(b, 1, 0, 9);  // line 10
  for (int i = 1; i < options->first_rows; ++i) {
    put_row(b, 1, 0, i == 1 ? 2 - options->first_rows : 1);
  }
  put_row(b, 2, 0x20, -5);  // line 5
  if (options->with_defined_file) {
    static const char define[] =
        "\x03"
        "defined.c\0"
        "\x01\0";  // and a zero

    object_file_put(line, 0, 1);
    put_uleb(line, sizeof define);
    object_file_put_bytes(line, define, sizeof define);
  }
  if (options->with_two_sequences) {
    put_advance(b, 0x10);
    put_end_sequence(line);
    put_set_address(b, options->start + options->first_line + 0x30);
    put_row(b, 1, 0, 12);  // line 13
  } else {
    put_row(b, options->with_defined_file ? 3 : 1, 0x10, 8);  // line 13
  }
  put_advance(b, (unsigned)options->size - 0x30 - options->first_line -
                     options->unlined_size);
  put_end_sequence(line);
  end_length(b, line, start);
}

uint64_t add_unit(struct dwarf_unit_sections *sections,
                  const struct unit_options *options) {
  const unsigned offset_form =
      options->version >= 4 ? FORM_SEC_OFFSET : FORM_DATA4;
  struct builder b = {.out = sections, .options = options};
  struct object_file *info = section(&b, DEBUG_INFO);
  size_t start;
  size_t inner;
  uint64_t reference;

  b.unit_offset = info->size;
  b.offset_size = options->is_dwarf64 ? 8 : 4;
  begin_index_sections(&b);
  start = begin_unit(&b);

  begin_entry(&b, TAG_COMPILE_UNIT, 1);
  if (options->version >= 5) {
    put_attribute(&b, AT_STR_OFFSETS_BASE, FORM_SEC_OFFSET, b.strings_base);
    put_attribute(&b, AT_ADDR_BASE, FORM_SEC_OFFSET, b.addresses_base);
    put_attribute(&b, AT_RNGLISTS_BASE, FORM_SEC_OFFSET, b.ranges_base);
  }
  put_string_attribute(&b, AT_NAME, options->name);
  put_string_attribute(&b, AT_COMP_DIR, "/build");
  if (options->ranges == RANGES_UNIT_BASE) {
    put_address_attribute(&b, AT_LOW_PC, options->start);
    put_range(&b, options->start, options->size);
  } else {
    put_low_high(&b, options->start, options->size);
  }
  if (!options->without_lines) {
    put_attribute(&b, AT_STMT_LIST,
                  options->is_dwarf64 && offset_form == FORM_DATA4
                      ? (unsigned)FORM_DATA8
                      : offset_form,
                  section(&b, DEBUG_LINE)->size);
  }
  end_attributes(&b);

  inner = info->size;
  begin_entry(&b, TAG_SUBPROGRAM, 0);
  put_string_attribute(&b, AT_NAME, "inner");
  put_attribute(&b, AT_INLINE, FORM_DATA1, 1);
  if (options->with_linkage_name) {
    put_string_attribute(&b, AT_LINKAGE_NAME, "inner_linkage");
  }
  put_attribute(&b, AT_DECL_LINE, FORM_DATA1, 4);
  end_attributes(&b);

  begin_entry(&b, TAG_SUBPROGRAM, 1);
  put_string_attribute(&b, AT_NAME, "outer");
  if (!options->without_function) {
    put_range(&b, options->start, options->size);
  }
  if (options->with_unused) {
    put_unused_attributes(&b);
  }
  end_attributes(&b);

  begin_entry(&b, TAG_INLINED_SUBROUTINE, 0);
  reference =
      options->reference_form == FORM_REF_ADDR ? inner : inner - b.unit_offset;
  if (options->reference_form == FORM_GNU_REF_ALT) {
    reference = options->alternate_inner;
  }
  put_attribute(&b, AT_ABSTRACT_ORIGIN, options->reference_form, reference);
  put_low_high(&b, options->start + 0x20, 0x10);
  put_attribute(&b, AT_CALL_FILE, FORM_DATA1, 1);
  put_attribute(&b, AT_CALL_LINE, FORM_DATA1, 12);
  end_attributes(&b);

  object_file_put(info, 0, 2);  // The ends of "outer" and of the unit.
  object_file_put(section(&b, DEBUG_ABBREV), 0, 1);
  end_length(&b, info, start);
  if (options->with_dwarf32_lines) {
    b.offset_size = 4;
  }
  put_line_table(&b);
  return inner;
}

void add_type_unit(struct dwarf_unit_sections *sections) {
  struct object_file *info = &sections->data[DEBUG_INFO];

  object_file_put(info, 21, 4);  // length
  object_file_put(info, 5, 2);
  object_file_put(info, 2, 1);  // DW_UT_type
  object_file_put(info, sizeof(void *), 1);
  object_file_put(info, 0, 4);   // abbreviations
  object_file_put(info, 1, 8);   // signature
  object_file_put(info, 24, 4);  // offset of the type
  object_file_put(info, 0, 1);
}

struct unit_options plain_unit(int version, uint64_t start) {
  const struct unit_options options = {
      .version = version,
      .address_size = sizeof(void *),
      .start = start,
      .size = 0x100,
      .name = "unit.c",
      .string_form = FORM_STRING,
      .address_form = FORM_ADDR,
      .reference_form = FORM_REF4,
      .ranges = RANGE_NONE,
  };
  return options;
}

void set_big_endian(struct dwarf_unit_sections *sections, int is_big) {
  for (size_t i = 0; i < (size_t)DEBUG_MAX; ++i) {
    sections->data[i].swap = LIBSTACKTRAIL_IS(ORDER_BIG) != (is_big != 0);
  }
}

void check_plain_line(const char *test, const struct lookup *result) {
  check_frame(test, result, 0, 1, "/build/unit.c", 10, "outer");
}

void check_inlined_line(const char *test, const struct lookup *result) {
  check_frame(test, result, 0, 2, "/build/include/inline.h", 5, "inner");
  check_frame(test, result, 1, 2, "/build/unit.c", 12, "outer");
}

void put_debug_sections(struct object_file *file,
                        const struct dwarf_unit_sections *sections,
                        size_t offsets[DEBUG_MAX]) {
  for (size_t i = 0; i < (size_t)DEBUG_MAX; ++i) {
    offsets[i] = file->size;
    object_file_put_bytes(file, sections->data[i].data, sections->data[i].size);
  }
}
