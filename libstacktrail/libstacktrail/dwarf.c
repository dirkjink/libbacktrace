// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Get file/line information from DWARF for backtraces.

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/filenames.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

// DWARF constants.

enum dwarf_tag {
  // Not in the standard: what a read behind the end of the data gives.
  DW_TAG_none = 0x00,
  DW_TAG_entry_point = 0x3,
  DW_TAG_compile_unit = 0x11,
  DW_TAG_inlined_subroutine = 0x1d,
  DW_TAG_subprogram = 0x2e,
  DW_TAG_skeleton_unit = 0x4a,
};

enum dwarf_form {
  // Not in the standard: what a read behind the end of the data gives.
  DW_FORM_none = 0x00,
  DW_FORM_addr = 0x01,
  DW_FORM_block2 = 0x03,
  DW_FORM_block4 = 0x04,
  DW_FORM_data2 = 0x05,
  DW_FORM_data4 = 0x06,
  DW_FORM_data8 = 0x07,
  DW_FORM_string = 0x08,
  DW_FORM_block = 0x09,
  DW_FORM_block1 = 0x0a,
  DW_FORM_data1 = 0x0b,
  DW_FORM_flag = 0x0c,
  DW_FORM_sdata = 0x0d,
  DW_FORM_strp = 0x0e,
  DW_FORM_udata = 0x0f,
  DW_FORM_ref_addr = 0x10,
  DW_FORM_ref1 = 0x11,
  DW_FORM_ref2 = 0x12,
  DW_FORM_ref4 = 0x13,
  DW_FORM_ref8 = 0x14,
  DW_FORM_ref_udata = 0x15,
  DW_FORM_indirect = 0x16,
  DW_FORM_sec_offset = 0x17,
  DW_FORM_exprloc = 0x18,
  DW_FORM_flag_present = 0x19,
  DW_FORM_ref_sig8 = 0x20,
  DW_FORM_strx = 0x1a,
  DW_FORM_addrx = 0x1b,
  DW_FORM_ref_sup4 = 0x1c,
  DW_FORM_strp_sup = 0x1d,
  DW_FORM_data16 = 0x1e,
  DW_FORM_line_strp = 0x1f,
  DW_FORM_implicit_const = 0x21,
  DW_FORM_loclistx = 0x22,
  DW_FORM_rnglistx = 0x23,
  DW_FORM_ref_sup8 = 0x24,
  DW_FORM_strx1 = 0x25,
  DW_FORM_strx2 = 0x26,
  DW_FORM_strx3 = 0x27,
  DW_FORM_strx4 = 0x28,
  DW_FORM_addrx1 = 0x29,
  DW_FORM_addrx2 = 0x2a,
  DW_FORM_addrx3 = 0x2b,
  DW_FORM_addrx4 = 0x2c,
  DW_FORM_GNU_addr_index = 0x1f01,
  DW_FORM_GNU_str_index = 0x1f02,
  DW_FORM_GNU_ref_alt = 0x1f20,
  DW_FORM_GNU_strp_alt = 0x1f21
};

enum dwarf_attribute {
  DW_AT_sibling = 0x01,
  DW_AT_location = 0x02,
  DW_AT_name = 0x03,
  DW_AT_ordering = 0x09,
  DW_AT_subscr_data = 0x0a,
  DW_AT_byte_size = 0x0b,
  DW_AT_bit_offset = 0x0c,
  DW_AT_bit_size = 0x0d,
  DW_AT_element_list = 0x0f,
  DW_AT_stmt_list = 0x10,
  DW_AT_low_pc = 0x11,
  DW_AT_high_pc = 0x12,
  DW_AT_language = 0x13,
  DW_AT_member = 0x14,
  DW_AT_discr = 0x15,
  DW_AT_discr_value = 0x16,
  DW_AT_visibility = 0x17,
  DW_AT_import = 0x18,
  DW_AT_string_length = 0x19,
  DW_AT_common_reference = 0x1a,
  DW_AT_comp_dir = 0x1b,
  DW_AT_const_value = 0x1c,
  DW_AT_containing_type = 0x1d,
  DW_AT_default_value = 0x1e,
  DW_AT_inline = 0x20,
  DW_AT_is_optional = 0x21,
  DW_AT_lower_bound = 0x22,
  DW_AT_producer = 0x25,
  DW_AT_prototyped = 0x27,
  DW_AT_return_addr = 0x2a,
  DW_AT_start_scope = 0x2c,
  DW_AT_bit_stride = 0x2e,
  DW_AT_upper_bound = 0x2f,
  DW_AT_abstract_origin = 0x31,
  DW_AT_accessibility = 0x32,
  DW_AT_address_class = 0x33,
  DW_AT_artificial = 0x34,
  DW_AT_base_types = 0x35,
  DW_AT_calling_convention = 0x36,
  DW_AT_count = 0x37,
  DW_AT_data_member_location = 0x38,
  DW_AT_decl_column = 0x39,
  DW_AT_decl_file = 0x3a,
  DW_AT_decl_line = 0x3b,
  DW_AT_declaration = 0x3c,
  DW_AT_discr_list = 0x3d,
  DW_AT_encoding = 0x3e,
  DW_AT_external = 0x3f,
  DW_AT_frame_base = 0x40,
  DW_AT_friend = 0x41,
  DW_AT_identifier_case = 0x42,
  DW_AT_macro_info = 0x43,
  DW_AT_namelist_items = 0x44,
  DW_AT_priority = 0x45,
  DW_AT_segment = 0x46,
  DW_AT_specification = 0x47,
  DW_AT_static_link = 0x48,
  DW_AT_type = 0x49,
  DW_AT_use_location = 0x4a,
  DW_AT_variable_parameter = 0x4b,
  DW_AT_virtuality = 0x4c,
  DW_AT_vtable_elem_location = 0x4d,
  DW_AT_allocated = 0x4e,
  DW_AT_associated = 0x4f,
  DW_AT_data_location = 0x50,
  DW_AT_byte_stride = 0x51,
  DW_AT_entry_pc = 0x52,
  DW_AT_use_UTF8 = 0x53,
  DW_AT_extension = 0x54,
  DW_AT_ranges = 0x55,
  DW_AT_trampoline = 0x56,
  DW_AT_call_column = 0x57,
  DW_AT_call_file = 0x58,
  DW_AT_call_line = 0x59,
  DW_AT_description = 0x5a,
  DW_AT_binary_scale = 0x5b,
  DW_AT_decimal_scale = 0x5c,
  DW_AT_small = 0x5d,
  DW_AT_decimal_sign = 0x5e,
  DW_AT_digit_count = 0x5f,
  DW_AT_picture_string = 0x60,
  DW_AT_mutable = 0x61,
  DW_AT_threads_scaled = 0x62,
  DW_AT_explicit = 0x63,
  DW_AT_object_pointer = 0x64,
  DW_AT_endianity = 0x65,
  DW_AT_elemental = 0x66,
  DW_AT_pure = 0x67,
  DW_AT_recursive = 0x68,
  DW_AT_signature = 0x69,
  DW_AT_main_subprogram = 0x6a,
  DW_AT_data_bit_offset = 0x6b,
  DW_AT_const_expr = 0x6c,
  DW_AT_enum_class = 0x6d,
  DW_AT_linkage_name = 0x6e,
  DW_AT_string_length_bit_size = 0x6f,
  DW_AT_string_length_byte_size = 0x70,
  DW_AT_rank = 0x71,
  DW_AT_str_offsets_base = 0x72,
  DW_AT_addr_base = 0x73,
  DW_AT_rnglists_base = 0x74,
  DW_AT_dwo_name = 0x76,
  DW_AT_reference = 0x77,
  DW_AT_rvalue_reference = 0x78,
  DW_AT_macros = 0x79,
  DW_AT_call_all_calls = 0x7a,
  DW_AT_call_all_source_calls = 0x7b,
  DW_AT_call_all_tail_calls = 0x7c,
  DW_AT_call_return_pc = 0x7d,
  DW_AT_call_value = 0x7e,
  DW_AT_call_origin = 0x7f,
  DW_AT_call_parameter = 0x80,
  DW_AT_call_pc = 0x81,
  DW_AT_call_tail_call = 0x82,
  DW_AT_call_target = 0x83,
  DW_AT_call_target_clobbered = 0x84,
  DW_AT_call_data_location = 0x85,
  DW_AT_call_data_value = 0x86,
  DW_AT_noreturn = 0x87,
  DW_AT_alignment = 0x88,
  DW_AT_export_symbols = 0x89,
  DW_AT_deleted = 0x8a,
  DW_AT_defaulted = 0x8b,
  DW_AT_loclists_base = 0x8c,
  DW_AT_lo_user = 0x2000,
  DW_AT_hi_user = 0x3fff,
  DW_AT_MIPS_fde = 0x2001,
  DW_AT_MIPS_loop_begin = 0x2002,
  DW_AT_MIPS_tail_loop_begin = 0x2003,
  DW_AT_MIPS_epilog_begin = 0x2004,
  DW_AT_MIPS_loop_unroll_factor = 0x2005,
  DW_AT_MIPS_software_pipeline_depth = 0x2006,
  DW_AT_MIPS_linkage_name = 0x2007,
  DW_AT_MIPS_stride = 0x2008,
  DW_AT_MIPS_abstract_name = 0x2009,
  DW_AT_MIPS_clone_origin = 0x200a,
  DW_AT_MIPS_has_inlines = 0x200b,
  DW_AT_HP_block_index = 0x2000,
  DW_AT_HP_unmodifiable = 0x2001,
  DW_AT_HP_prologue = 0x2005,
  DW_AT_HP_epilogue = 0x2008,
  DW_AT_HP_actuals_stmt_list = 0x2010,
  DW_AT_HP_proc_per_section = 0x2011,
  DW_AT_HP_raw_data_ptr = 0x2012,
  DW_AT_HP_pass_by_reference = 0x2013,
  DW_AT_HP_opt_level = 0x2014,
  DW_AT_HP_prof_version_id = 0x2015,
  DW_AT_HP_opt_flags = 0x2016,
  DW_AT_HP_cold_region_low_pc = 0x2017,
  DW_AT_HP_cold_region_high_pc = 0x2018,
  DW_AT_HP_all_variables_modifiable = 0x2019,
  DW_AT_HP_linkage_name = 0x201a,
  DW_AT_HP_prof_flags = 0x201b,
  DW_AT_HP_unit_name = 0x201f,
  DW_AT_HP_unit_size = 0x2020,
  DW_AT_HP_widened_byte_size = 0x2021,
  DW_AT_HP_definition_points = 0x2022,
  DW_AT_HP_default_location = 0x2023,
  DW_AT_HP_is_result_param = 0x2029,
  DW_AT_sf_names = 0x2101,
  DW_AT_src_info = 0x2102,
  DW_AT_mac_info = 0x2103,
  DW_AT_src_coords = 0x2104,
  DW_AT_body_begin = 0x2105,
  DW_AT_body_end = 0x2106,
  DW_AT_GNU_vector = 0x2107,
  DW_AT_GNU_guarded_by = 0x2108,
  DW_AT_GNU_pt_guarded_by = 0x2109,
  DW_AT_GNU_guarded = 0x210a,
  DW_AT_GNU_pt_guarded = 0x210b,
  DW_AT_GNU_locks_excluded = 0x210c,
  DW_AT_GNU_exclusive_locks_required = 0x210d,
  DW_AT_GNU_shared_locks_required = 0x210e,
  DW_AT_GNU_odr_signature = 0x210f,
  DW_AT_GNU_template_name = 0x2110,
  DW_AT_GNU_call_site_value = 0x2111,
  DW_AT_GNU_call_site_data_value = 0x2112,
  DW_AT_GNU_call_site_target = 0x2113,
  DW_AT_GNU_call_site_target_clobbered = 0x2114,
  DW_AT_GNU_tail_call = 0x2115,
  DW_AT_GNU_all_tail_call_sites = 0x2116,
  DW_AT_GNU_all_call_sites = 0x2117,
  DW_AT_GNU_all_source_call_sites = 0x2118,
  DW_AT_GNU_macros = 0x2119,
  DW_AT_GNU_deleted = 0x211a,
  DW_AT_GNU_dwo_name = 0x2130,
  DW_AT_GNU_dwo_id = 0x2131,
  DW_AT_GNU_ranges_base = 0x2132,
  DW_AT_GNU_addr_base = 0x2133,
  DW_AT_GNU_pubnames = 0x2134,
  DW_AT_GNU_pubtypes = 0x2135,
  DW_AT_GNU_discriminator = 0x2136,
  DW_AT_GNU_locviews = 0x2137,
  DW_AT_GNU_entry_view = 0x2138,
  DW_AT_VMS_rtnbeg_pd_address = 0x2201,
  DW_AT_use_GNAT_descriptive_type = 0x2301,
  DW_AT_GNAT_descriptive_type = 0x2302,
  DW_AT_GNU_numerator = 0x2303,
  DW_AT_GNU_denominator = 0x2304,
  DW_AT_GNU_bias = 0x2305,
  DW_AT_upc_threads_scaled = 0x3210,
  DW_AT_PGI_lbase = 0x3a00,
  DW_AT_PGI_soffset = 0x3a01,
  DW_AT_PGI_lstride = 0x3a02,
  DW_AT_APPLE_optimized = 0x3fe1,
  DW_AT_APPLE_flags = 0x3fe2,
  DW_AT_APPLE_isa = 0x3fe3,
  DW_AT_APPLE_block = 0x3fe4,
  DW_AT_APPLE_major_runtime_vers = 0x3fe5,
  DW_AT_APPLE_runtime_class = 0x3fe6,
  DW_AT_APPLE_omit_frame_ptr = 0x3fe7,
  DW_AT_APPLE_property_name = 0x3fe8,
  DW_AT_APPLE_property_getter = 0x3fe9,
  DW_AT_APPLE_property_setter = 0x3fea,
  DW_AT_APPLE_property_attribute = 0x3feb,
  DW_AT_APPLE_objc_complete_type = 0x3fec,
  DW_AT_APPLE_property = 0x3fed
};

enum dwarf_line_number_op {
  DW_LNS_extended_op = 0x0,
  DW_LNS_copy = 0x1,
  DW_LNS_advance_pc = 0x2,
  DW_LNS_advance_line = 0x3,
  DW_LNS_set_file = 0x4,
  DW_LNS_set_column = 0x5,
  DW_LNS_negate_stmt = 0x6,
  DW_LNS_set_basic_block = 0x7,
  DW_LNS_const_add_pc = 0x8,
  DW_LNS_fixed_advance_pc = 0x9,
  DW_LNS_set_prologue_end = 0xa,
  DW_LNS_set_epilogue_begin = 0xb,
  DW_LNS_set_isa = 0xc,
};

enum dwarf_extended_line_number_op {
  DW_LNE_end_sequence = 0x1,
  DW_LNE_set_address = 0x2,
  DW_LNE_define_file = 0x3,
  DW_LNE_set_discriminator = 0x4,
};

enum dwarf_line_number_content_type {
  DW_LNCT_path = 0x1,
  DW_LNCT_directory_index = 0x2,
  DW_LNCT_timestamp = 0x3,
  DW_LNCT_size = 0x4,
  DW_LNCT_MD5 = 0x5,
  DW_LNCT_lo_user = 0x2000,
  DW_LNCT_hi_user = 0x3fff
};

enum dwarf_range_list_entry {
  DW_RLE_end_of_list = 0x00,
  DW_RLE_base_addressx = 0x01,
  DW_RLE_startx_endx = 0x02,
  DW_RLE_startx_length = 0x03,
  DW_RLE_offset_pair = 0x04,
  DW_RLE_base_address = 0x05,
  DW_RLE_start_end = 0x06,
  DW_RLE_start_length = 0x07
};

enum dwarf_unit_type {
  DW_UT_compile = 0x01,
  DW_UT_type = 0x02,
  DW_UT_partial = 0x03,
  DW_UT_skeleton = 0x04,
  DW_UT_split_compile = 0x05,
  DW_UT_split_type = 0x06,
  DW_UT_lo_user = 0x80,
  DW_UT_hi_user = 0xff
};

#if !defined(HAVE_DECL_STRNLEN) || !HAVE_DECL_STRNLEN

// If strnlen is not declared, provide our own version.

static size_t xstrnlen(const char *s, size_t maxlen) {
  size_t i;

  for (i = 0; i < maxlen; ++i) {
    if (s[i] == '\0') {
      break;
    }
  }
  return i;
}

#  define strnlen xstrnlen

#endif

// A buffer to read DWARF info.

struct dwarf_buf {
  // Buffer name for error messages.
  const char *name;
  // Start of the buffer.
  const unsigned char *start;
  // Next byte to read.
  const unsigned char *buf;
  // The number of bytes remaining.
  size_t left;
  // Whether the data is big-endian.
  int is_bigendian;
  // Error callback routine.
  stacktrail_error_callback error_callback;
  // Data for error_callback.
  void *data;
  // Non-zero if we've reported an underflow error.
  int reported_underflow;
};

// A single attribute in a DWARF abbreviation.

struct attr {
  // The attribute name.
  enum dwarf_attribute name;
  // The attribute form.
  enum dwarf_form form;
  // The attribute value, for DW_FORM_implicit_const.
  int64_t val;
};

// A single DWARF abbreviation.

struct abbrev {
  // The abbrev code--the number used to refer to the abbrev.
  uint64_t code;
  // The entry tag.
  enum dwarf_tag tag;
  // Non-zero if this abbrev has child entries.
  int has_children;
  // The number of attributes.
  size_t num_attrs;
  // The attributes.
  struct attr *attrs;
};

// The DWARF abbreviations for a compilation unit.  They stay as long as the
// unit, because lookups read its functions with them.  Units with the same
// abbreviations share the vector.  Most DWARF readers seem to use a hash table
// to map abbrev ID's to abbrev entries.  However, we primarily care about GCC,
// and GCC simply issues ID's in numerical order starting at 1.  So we simply
// keep a sorted vector, and try to just look up the code.

struct abbrevs {
  // The number of abbrevs in the vector.
  size_t num_abbrevs;
  // The abbrevs, sorted by the code field.
  struct abbrev *abbrevs;
};

// The different kinds of attribute values.

enum attr_val_encoding {
  // No attribute value.
  ATTR_VAL_NONE,
  // An address.
  ATTR_VAL_ADDRESS,
  // An index into the .debug_addr section, whose value is relative to
  // the DW_AT_addr_base attribute of the compilation unit.
  ATTR_VAL_ADDRESS_INDEX,
  // An unsigned integer.
  ATTR_VAL_UINT,
  // A signed integer.
  ATTR_VAL_SINT,
  // A string.
  ATTR_VAL_STRING,
  // An index into the .debug_str_offsets section.
  ATTR_VAL_STRING_INDEX,
  // An offset to other data in the containing unit.
  ATTR_VAL_REF_UNIT,
  // An offset to other data within the .debug_info section.
  ATTR_VAL_REF_INFO,
  // An offset to other data within the alt .debug_info section.
  ATTR_VAL_REF_ALT_INFO,
  // An offset to data in some other section.
  ATTR_VAL_REF_SECTION,
  // A type signature.
  ATTR_VAL_REF_TYPE,
  // An index into the .debug_rnglists section.
  ATTR_VAL_RNGLISTS_INDEX,
  // A block of data (not represented).
  ATTR_VAL_BLOCK,
  // An expression (not represented).
  ATTR_VAL_EXPR,
};

// An attribute value.

struct attr_val {
  // How the value is stored in the field u.
  enum attr_val_encoding encoding;
  union {
    // ATTR_VAL_ADDRESS*, ATTR_VAL_UINT, ATTR_VAL_REF*.
    uint64_t uint;
    // ATTR_VAL_SINT.
    int64_t sint;
    // ATTR_VAL_STRING.
    const char *string;
    // ATTR_VAL_BLOCK not stored.
  } u;
};

// The name of a directory or a file in a line number program header.

struct line_path {
  // The name, or NULL.
  const char *name;
  // Whether the name was put together in memory of its own, instead of being in
  // a section.
  int is_allocated;
};

// The line number program header.

struct line_header {
  // The version of the line number information.
  int version;
  // Address size.
  int addrsize;
  // The minimum instruction length.
  unsigned int min_insn_len;
  // The maximum number of ops per instruction.
  unsigned int max_ops_per_insn;
  // The line base for special opcodes.
  int line_base;
  // The line range for special opcodes.
  unsigned int line_range;
  // The opcode base--the first special opcode.
  unsigned int opcode_base;
  // Opcode lengths, indexed by opcode - 1.
  const unsigned char *opcode_lengths;
  // The number of directory entries.
  size_t dirs_count;
  // The directory entries.
  struct line_path *dirs;
  // The number of filenames.
  size_t filenames_count;
  // The filenames.
  struct line_path *filenames;
  // The number of entries that filenames has room for, if DW_LNE_define_file
  // made it larger, and 0 otherwise.
  size_t filenames_alc;
};

// A format description from a line header.

struct line_header_format {
  int lnct;              // LNCT code.
  enum dwarf_form form;  // Form of entry data.
};

// Map a single PC value to a file/line.  We will keep a vector of
// these sorted by PC value.  Each file/line will be correct from the
// PC up to the PC of the next entry if there is one.  We allocate one
// extra entry at the end so that we can use bsearch.

struct line {
  // PC.
  uintptr_t pc;
  // File name.  Many entries in the array are expected to point to
  // the same file name.
  const char *filename;
  // Line number.
  int lineno;
  // Discriminator.
  int disc;
  // Index of the object in the original array read from the DWARF
  // section, before it has been sorted.  The index makes it possible
  // to use Quicksort and maintain stability.  -1 marks the end of a
  // sequence: no line is known from there on.  So it comes before the first
  // line of a sequence that starts at the same PC.
  int idx;
};

// A growable vector of line number information.  This is used while
// reading the line numbers.

struct line_vector {
  // Memory.  This is an array of struct line.
  struct stacktrail_vector vec;
  // Number of valid mappings.
  size_t count;
};

// A function described in the debug info.

struct function {
  // The name of the function.
  const char *name;
  // If this is an inlined function, the filename of the call
  // site.
  const char *caller_filename;
  // If this is an inlined function, the line number of the call
  // site.
  int caller_lineno;
  // If this is an inlined function, the discriminator of the call
  // site.
  unsigned int caller_disc;
  // The line number of the declaration.
  int decl_lineno;
  // Map PC ranges to inlined functions.
  struct function_addrs *function_addrs;
  size_t function_addrs_count;
  // The function of the unit that was read before this one, or NULL.
  struct function *previous;
};

// An address range for a function.  This maps a PC value to a
// specific function.

struct function_addrs {
  // Range is LOW <= PC < HIGH.
  uintptr_t low;
  uintptr_t high;
  // Function for this address range.
  struct function *function;
};

// A growable vector of function address ranges.

struct function_vector {
  // Memory.  This is an array of struct function_addrs.
  struct stacktrail_vector vec;
  // Number of address ranges present.
  size_t count;
};

// A DWARF compilation unit.  This only holds the information we need
// to map a PC to a file and line.

struct unit {
  // The first entry for this compilation unit.
  const unsigned char *unit_data;
  // The length of the data for this compilation unit.
  size_t unit_data_len;
  // The offset of UNIT_DATA from the start of the information for
  // this compilation unit.
  size_t unit_data_offset;
  // Offset of the start of the compilation unit from the start of the
  // .debug_info section.
  size_t low_offset;
  // Offset of the end of the compilation unit from the start of the
  // .debug_info section.
  size_t high_offset;
  // DWARF version.
  int version;
  // Whether unit is DWARF64.
  int is_dwarf64;
  // Address size.
  int addrsize;
  // The start of the unit (DW_AT_low_pc), which is the base address of the
  // range lists of the unit and its functions.
  uintptr_t low_pc;
  // Offset into line number information, if there is any.
  off_t lineoff;
  int have_lineoff;
  // Offset of compilation unit in .debug_str_offsets.
  uint64_t str_offsets_base;
  // Offset of compilation unit in .debug_addr.
  uint64_t addr_base;
  // Offset of compilation unit in .debug_rnglists.
  uint64_t rnglists_base;
  // Primary source file.
  const char *filename;
  // Compilation command working directory.
  const char *comp_dir;
  // The abbreviations for this unit.
  struct abbrevs abbrevs;

  // The fields above this point are read in during initialization and
  // may be accessed freely.  The fields below this point are read in
  // as needed, and therefore require care, as different threads may
  // try to initialize them simultaneously.

  // Absolute file name, only set if needed.
  const char *abs_filename;

  // Lines and functions.  This is NULL if they have not been read, also for
  // lack of memory, and &unusable_unit_code if there are no lines or they
  // cannot be read.  If only the functions could not be read, it has the lines
  // alone.
  const struct unit_code *code;
};

// The lines and functions of a unit.  A thread fills this in before it stores
// the pointer in the unit, so that the members always belong together.

struct unit_code {
  // PC to line number mapping.
  struct line *lines;
  // Number of entries in lines.
  size_t lines_count;
  // PC ranges to function.
  struct function_addrs *function_addrs;
  size_t function_addrs_count;
  // Whether there was not enough memory for the functions, so that it is worth
  // another try.
  int is_incomplete;
};

static const struct unit_code unusable_unit_code;

// An address range for a compilation unit.  This maps a PC value to a
// specific compilation unit.  Note that we invert the representation
// in DWARF: instead of listing the units and attaching a list of
// ranges, we list the ranges and have each one point to the unit.
// This lets us do a binary search to find the unit.

struct unit_addrs {
  // Range is LOW <= PC < HIGH.
  uintptr_t low;
  uintptr_t high;
  // Compilation unit for this address range.
  struct unit *u;
};

// A growable vector of compilation unit address ranges.

struct unit_addrs_vector {
  // Memory.  This is an array of struct unit_addrs.
  struct stacktrail_vector vec;
  // Number of address ranges present.
  size_t count;
  // Address 0 of the file with the base address added.
  uintptr_t zero;
};

// A growable vector of compilation unit pointer.

struct unit_vector {
  struct stacktrail_vector vec;
  size_t count;
};

// The information we need to map a PC to a file and line.

struct dwarf_data {
  // The link to the data for the next file we know about.
  struct stacktrail_list_entry link;
  // The data for .gnu_debugaltlink.
  struct dwarf_data *altlink;
  // The base address mapping for this file.
  struct stacktrail_base_address base_address;
  // A sorted list of address ranges.
  struct unit_addrs *addrs;
  // Number of address ranges in list.
  size_t addrs_count;
  // A sorted list of units.
  struct unit **units;
  // Number of units in the list.
  size_t units_count;
  // The unparsed DWARF debug data.
  struct dwarf_sections dwarf_sections;
  // Whether the data is big-endian or not.
  int is_bigendian;
  // A vector used for function addresses.  We keep this here so that
  // we can grow the vector as we read more functions.
  struct function_vector fvec;
};

// Limits for corrupt data, which may refer to itself or be nested as deeply as
// it has bytes; following it would use up the stack, which can be small in a
// thread or a signal handler.  Compilers stay far below both.

// How deeply functions with a name may be nested in a unit, most of them
// inlined into each other.  Other entries have no limit: they need no memory.
#define DWARF_MAX_DEPTH 1024

// How many inlined functions one call of report_inlined_functions handles.
#define DWARF_INLINED_PER_CALL 32

// How many references to other entries are followed to find one name.
#define DWARF_MAX_REFERENCES 64

// Return a buffer for reading LEFT bytes at BUF, inside the section NAME that
// begins at START.

static struct dwarf_buf make_dwarf_buf(const char *name,
                                       const unsigned char *start,
                                       const unsigned char *buf, size_t left,
                                       int is_bigendian,
                                       stacktrail_error_callback error_callback,
                                       void *data) {
  const struct dwarf_buf ret = {.name = name,
                                .start = start,
                                .buf = buf,
                                .left = left,
                                .is_bigendian = is_bigendian,
                                .error_callback = error_callback,
                                .data = data,
                                .reported_underflow = 0};
  return ret;
}

// Report an error for a DWARF buffer.

static void dwarf_buf_error(const struct dwarf_buf *buf, const char *msg,
                            int errnum) {
  char b[200];

  snprintf(b, sizeof b, "%s in %s at %d", msg, buf->name,
           (int)(buf->buf - buf->start));
  buf->error_callback(buf->data, b, errnum);
}

// Require at least COUNT bytes in BUF.  Return 1 if all is well, 0 on
// error.

static int require(struct dwarf_buf *buf, size_t count) {
  if (buf->left >= count) {
    return 1;
  }

  if (!buf->reported_underflow) {
    dwarf_buf_error(buf, "DWARF underflow", 0);
    buf->reported_underflow = 1;
  }

  return 0;
}

// Advance COUNT bytes in BUF.  Return 1 if all is well, 0 on
// error.

static int advance(struct dwarf_buf *buf, size_t count) {
  if (!require(buf, count)) {
    return 0;
  }
  buf->buf += count;
  buf->left -= count;
  return 1;
}

// Read one zero-terminated string from BUF and advance past the string.

static const char *read_string(struct dwarf_buf *buf) {
  const char *p = (const char *)buf->buf;
  size_t len = strnlen(p, buf->left);

  // - If len == left, we ran out of buffer before finding the zero terminator.
  //   Generate an error by advancing len + 1.
  // - If len < left, advance by len + 1 to skip past the zero terminator.
  size_t count = len + 1;

  if (!advance(buf, count)) {
    return NULL;
  }

  return p;
}

// Read one byte from BUF and advance 1 byte.

static unsigned char read_byte(struct dwarf_buf *buf) {
  const unsigned char *p = buf->buf;

  if (!advance(buf, 1)) {
    return 0;
  }
  return p[0];
}

// Read a signed char from BUF and advance 1 byte.

static int read_sbyte(struct dwarf_buf *buf) {
  const unsigned char *p = buf->buf;

  if (!advance(buf, 1)) {
    return 0;
  }
  return (*p ^ 0x80) - 0x80;
}

// Read a uint16 from BUF and advance 2 bytes.

static uint16_t read_uint16(struct dwarf_buf *buf) {
  const unsigned char *p = buf->buf;

  if (!advance(buf, 2)) {
    return 0;
  }
  if (buf->is_bigendian) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
  }
  return (uint16_t)(((uint16_t)p[1] << 8) | (uint16_t)p[0]);
}

// Read a 24 bit value from BUF and advance 3 bytes.

static uint32_t read_uint24(struct dwarf_buf *buf) {
  const unsigned char *p = buf->buf;

  if (!advance(buf, 3)) {
    return 0;
  }
  if (buf->is_bigendian) {
    return (((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | (uint32_t)p[2]);
  }
  return (((uint32_t)p[2] << 16) | ((uint32_t)p[1] << 8) | (uint32_t)p[0]);
}

// Read a uint32 from BUF and advance 4 bytes.

static uint32_t read_uint32(struct dwarf_buf *buf) {
  const unsigned char *p = buf->buf;

  if (!advance(buf, 4)) {
    return 0;
  }
  if (buf->is_bigendian) {
    return (((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
            ((uint32_t)p[2] << 8) | (uint32_t)p[3]);
  }
  return (((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) |
          ((uint32_t)p[1] << 8) | (uint32_t)p[0]);
}

// Read a uint64 from BUF and advance 8 bytes.

static uint64_t read_uint64(struct dwarf_buf *buf) {
  const unsigned char *p = buf->buf;

  if (!advance(buf, 8)) {
    return 0;
  }
  if (buf->is_bigendian) {
    return (((uint64_t)p[0] << 56) | ((uint64_t)p[1] << 48) |
            ((uint64_t)p[2] << 40) | ((uint64_t)p[3] << 32) |
            ((uint64_t)p[4] << 24) | ((uint64_t)p[5] << 16) |
            ((uint64_t)p[6] << 8) | (uint64_t)p[7]);
  }
  return (((uint64_t)p[7] << 56) | ((uint64_t)p[6] << 48) |
          ((uint64_t)p[5] << 40) | ((uint64_t)p[4] << 32) |
          ((uint64_t)p[3] << 24) | ((uint64_t)p[2] << 16) |
          ((uint64_t)p[1] << 8) | (uint64_t)p[0]);
}

// Read an offset from BUF and advance the appropriate number of
// bytes.

static uint64_t read_offset(struct dwarf_buf *buf, int is_dwarf64) {
  if (is_dwarf64) {
    return read_uint64(buf);
  }
  return read_uint32(buf);
}

// Read an address from BUF and advance the appropriate number of
// bytes.

static uint64_t read_address(struct dwarf_buf *buf, int addrsize) {
  switch (addrsize) {
    case 1:
      return read_byte(buf);
    case 2:
      return read_uint16(buf);
    case 4:
      return read_uint32(buf);
    case 8:
      return read_uint64(buf);
    default:
      dwarf_buf_error(buf, "unrecognized address size", 0);
      return 0;
  }
}

// Return whether a value is the highest possible address, given the
// address size.

static int is_highest_address(uint64_t address, int addrsize) {
  switch (addrsize) {
    case 1:
      return address == (unsigned char)-1;
    case 2:
      return address == (uint16_t)-1;
    case 4:
      return address == (uint32_t)-1;
    case 8:
      return address == (uint64_t)-1;
    default:
      return 0;
  }
}

// Read an unsigned LEB128 number.

static uint64_t read_uleb128(struct dwarf_buf *buf) {
  uint64_t ret;
  unsigned int shift;
  int overflow;
  unsigned char b;

  ret = 0;
  shift = 0;
  overflow = 0;
  do {
    const unsigned char *p;

    p = buf->buf;
    if (!advance(buf, 1)) {
      return 0;
    }
    b = *p;
    if (shift < 64) {
      ret |= ((uint64_t)(b & 0x7f)) << shift;
    } else if (!overflow) {
      dwarf_buf_error(buf, "LEB128 overflows uint64_t", 0);
      overflow = 1;
    }
    shift += 7;
  } while ((b & 0x80) != 0);

  return ret;
}

// Read a signed LEB128 number.

static int64_t read_sleb128(struct dwarf_buf *buf) {
  uint64_t val;
  unsigned int shift;
  int overflow;
  unsigned char b;

  val = 0;
  shift = 0;
  overflow = 0;
  do {
    const unsigned char *p;

    p = buf->buf;
    if (!advance(buf, 1)) {
      return 0;
    }
    b = *p;
    if (shift < 64) {
      val |= ((uint64_t)(b & 0x7f)) << shift;
    } else if (!overflow) {
      dwarf_buf_error(buf, "signed LEB128 overflows uint64_t", 0);
      overflow = 1;
    }
    shift += 7;
  } while ((b & 0x80) != 0);

  if ((b & 0x40) != 0 && shift < 64) {
    val |= ((uint64_t)-1) << shift;
  }

  return (int64_t)val;
}

// Read initial_length from BUF and advance the appropriate number of bytes.

static uint64_t read_initial_length(struct dwarf_buf *buf, int *is_dwarf64) {
  uint64_t len;

  len = read_uint32(buf);
  if (len == 0xffffffff) {
    len = read_uint64(buf);
    *is_dwarf64 = 1;
  } else {
    *is_dwarf64 = 0;
  }

  return len;
}

// Free an abbreviations structure.

static void free_abbrevs(struct stacktrail_state *state,
                         struct abbrevs *abbrevs,
                         stacktrail_error_callback error_callback, void *data) {
  size_t i;

  for (i = 0; i < abbrevs->num_abbrevs; ++i) {
    stacktrail_free(state, abbrevs->abbrevs[i].attrs,
                    abbrevs->abbrevs[i].num_attrs * sizeof(struct attr),
                    error_callback, data);
  }
  stacktrail_free(state, abbrevs->abbrevs,
                  abbrevs->num_abbrevs * sizeof(struct abbrev), error_callback,
                  data);
  abbrevs->num_abbrevs = 0;
  abbrevs->abbrevs = NULL;
}

// Read an attribute value.  Returns 1 on success, 0 on failure.  On success
// VAL->encoding says what the value is and which member of VAL->u has it.
// Blocks and expressions are skipped: they have their encoding, but no value,
// because we don't care about them.  The encoding is ATTR_VAL_NONE if the
// value is in the alternate file and ALTLINK is NULL.

static int read_attribute(enum dwarf_form form, uint64_t implicit_val,
                          struct dwarf_buf *buf, int is_dwarf64, int version,
                          int addrsize,
                          const struct dwarf_sections *dwarf_sections,
                          const struct dwarf_data *altlink,
                          struct attr_val *val) {
  // Avoid warnings about val.u.FIELD may be used uninitialized if
  // this function is inlined.  The warnings aren't valid but can
  // occur because the different fields are set and used
  // conditionally.
  memset(val, 0, sizeof *val);

  // The form may be in the data.  A loop, because a corrupt file may chain as
  // many of them as it has bytes.
  while (form == DW_FORM_indirect) {
    form = (enum dwarf_form)read_uleb128(buf);
    if (form == DW_FORM_implicit_const) {
      dwarf_buf_error(buf, "DW_FORM_indirect to DW_FORM_implicit_const", 0);
      return 0;
    }
  }

  switch (form) {
    case DW_FORM_addr:
      val->encoding = ATTR_VAL_ADDRESS;
      val->u.uint = read_address(buf, addrsize);
      return 1;
    case DW_FORM_block2:
      val->encoding = ATTR_VAL_BLOCK;
      return advance(buf, read_uint16(buf));
    case DW_FORM_block4:
      val->encoding = ATTR_VAL_BLOCK;
      return advance(buf, read_uint32(buf));
    case DW_FORM_data2:
      val->encoding = ATTR_VAL_UINT;
      val->u.uint = read_uint16(buf);
      return 1;
    case DW_FORM_data4:
      val->encoding = ATTR_VAL_UINT;
      val->u.uint = read_uint32(buf);
      return 1;
    case DW_FORM_data8:
      val->encoding = ATTR_VAL_UINT;
      val->u.uint = read_uint64(buf);
      return 1;
    case DW_FORM_data16:
      val->encoding = ATTR_VAL_BLOCK;
      return advance(buf, 16);
    case DW_FORM_string:
      val->encoding = ATTR_VAL_STRING;
      val->u.string = read_string(buf);
      return val->u.string == NULL ? 0 : 1;
    case DW_FORM_block:
      val->encoding = ATTR_VAL_BLOCK;
      return advance(buf, read_uleb128(buf));
    case DW_FORM_block1:
      val->encoding = ATTR_VAL_BLOCK;
      return advance(buf, read_byte(buf));
    case DW_FORM_data1:
      val->encoding = ATTR_VAL_UINT;
      val->u.uint = read_byte(buf);
      return 1;
    case DW_FORM_flag:
      val->encoding = ATTR_VAL_UINT;
      val->u.uint = read_byte(buf);
      return 1;
    case DW_FORM_sdata:
      val->encoding = ATTR_VAL_SINT;
      val->u.sint = read_sleb128(buf);
      return 1;
    case DW_FORM_strp: {
      uint64_t offset;

      offset = read_offset(buf, is_dwarf64);
      if (offset >= dwarf_sections->size[DEBUG_STR]) {
        dwarf_buf_error(buf, "DW_FORM_strp out of range", 0);
        return 0;
      }
      val->encoding = ATTR_VAL_STRING;
      val->u.string = (const char *)dwarf_sections->data[DEBUG_STR] + offset;
      return 1;
    }
    case DW_FORM_line_strp: {
      uint64_t offset;

      offset = read_offset(buf, is_dwarf64);
      if (offset >= dwarf_sections->size[DEBUG_LINE_STR]) {
        dwarf_buf_error(buf, "DW_FORM_line_strp out of range", 0);
        return 0;
      }
      val->encoding = ATTR_VAL_STRING;
      val->u.string =
          (const char *)dwarf_sections->data[DEBUG_LINE_STR] + offset;
      return 1;
    }
    case DW_FORM_udata:
      val->encoding = ATTR_VAL_UINT;
      val->u.uint = read_uleb128(buf);
      return 1;
    case DW_FORM_ref_addr:
      val->encoding = ATTR_VAL_REF_INFO;
      if (version == 2) {
        val->u.uint = read_address(buf, addrsize);
      } else {
        val->u.uint = read_offset(buf, is_dwarf64);
      }
      return 1;
    case DW_FORM_ref1:
      val->encoding = ATTR_VAL_REF_UNIT;
      val->u.uint = read_byte(buf);
      return 1;
    case DW_FORM_ref2:
      val->encoding = ATTR_VAL_REF_UNIT;
      val->u.uint = read_uint16(buf);
      return 1;
    case DW_FORM_ref4:
      val->encoding = ATTR_VAL_REF_UNIT;
      val->u.uint = read_uint32(buf);
      return 1;
    case DW_FORM_ref8:
      val->encoding = ATTR_VAL_REF_UNIT;
      val->u.uint = read_uint64(buf);
      return 1;
    case DW_FORM_ref_udata:
      val->encoding = ATTR_VAL_REF_UNIT;
      val->u.uint = read_uleb128(buf);
      return 1;
    case DW_FORM_sec_offset:
      val->encoding = ATTR_VAL_REF_SECTION;
      val->u.uint = read_offset(buf, is_dwarf64);
      return 1;
    case DW_FORM_exprloc:
      val->encoding = ATTR_VAL_EXPR;
      return advance(buf, read_uleb128(buf));
    case DW_FORM_flag_present:
      val->encoding = ATTR_VAL_UINT;
      val->u.uint = 1;
      return 1;
    case DW_FORM_ref_sig8:
      val->encoding = ATTR_VAL_REF_TYPE;
      val->u.uint = read_uint64(buf);
      return 1;
    case DW_FORM_strx:
    case DW_FORM_strx1:
    case DW_FORM_strx2:
    case DW_FORM_strx3:
    case DW_FORM_strx4: {
      uint64_t offset;

      switch (form) {
        case DW_FORM_strx:
          offset = read_uleb128(buf);
          break;
        case DW_FORM_strx1:
          offset = read_byte(buf);
          break;
        case DW_FORM_strx2:
          offset = read_uint16(buf);
          break;
        case DW_FORM_strx3:
          offset = read_uint24(buf);
          break;
        case DW_FORM_strx4:
          offset = read_uint32(buf);
          break;
        default:
          // This case can't happen.
          return 0;
      }
      val->encoding = ATTR_VAL_STRING_INDEX;
      val->u.uint = offset;
      return 1;
    }
    case DW_FORM_addrx:
    case DW_FORM_addrx1:
    case DW_FORM_addrx2:
    case DW_FORM_addrx3:
    case DW_FORM_addrx4: {
      uint64_t offset;

      switch (form) {
        case DW_FORM_addrx:
          offset = read_uleb128(buf);
          break;
        case DW_FORM_addrx1:
          offset = read_byte(buf);
          break;
        case DW_FORM_addrx2:
          offset = read_uint16(buf);
          break;
        case DW_FORM_addrx3:
          offset = read_uint24(buf);
          break;
        case DW_FORM_addrx4:
          offset = read_uint32(buf);
          break;
        default:
          // This case can't happen.
          return 0;
      }
      val->encoding = ATTR_VAL_ADDRESS_INDEX;
      val->u.uint = offset;
      return 1;
    }
    case DW_FORM_ref_sup4:
      val->encoding = ATTR_VAL_REF_SECTION;
      val->u.uint = read_uint32(buf);
      return 1;
    case DW_FORM_ref_sup8:
      val->encoding = ATTR_VAL_REF_SECTION;
      val->u.uint = read_uint64(buf);
      return 1;
    case DW_FORM_implicit_const:
      val->encoding = ATTR_VAL_UINT;
      val->u.uint = implicit_val;
      return 1;
    case DW_FORM_loclistx:
      // We don't distinguish this from DW_FORM_sec_offset.  It
      // shouldn't matter since we don't care about loclists.
      val->encoding = ATTR_VAL_REF_SECTION;
      val->u.uint = read_uleb128(buf);
      return 1;
    case DW_FORM_rnglistx:
      val->encoding = ATTR_VAL_RNGLISTS_INDEX;
      val->u.uint = read_uleb128(buf);
      return 1;
    case DW_FORM_GNU_addr_index:
      val->encoding = ATTR_VAL_REF_SECTION;
      val->u.uint = read_uleb128(buf);
      return 1;
    case DW_FORM_GNU_str_index:
      val->encoding = ATTR_VAL_REF_SECTION;
      val->u.uint = read_uleb128(buf);
      return 1;
    case DW_FORM_GNU_ref_alt:
      val->u.uint = read_offset(buf, is_dwarf64);
      if (altlink == NULL) {
        val->encoding = ATTR_VAL_NONE;
        return 1;
      }
      val->encoding = ATTR_VAL_REF_ALT_INFO;
      return 1;
    case DW_FORM_strp_sup:
    case DW_FORM_GNU_strp_alt: {
      uint64_t offset;

      offset = read_offset(buf, is_dwarf64);
      if (altlink == NULL) {
        val->encoding = ATTR_VAL_NONE;
        return 1;
      }
      if (offset >= altlink->dwarf_sections.size[DEBUG_STR]) {
        dwarf_buf_error(buf, "DW_FORM_strp_sup out of range", 0);
        return 0;
      }
      val->encoding = ATTR_VAL_STRING;
      val->u.string =
          (const char *)altlink->dwarf_sections.data[DEBUG_STR] + offset;
      return 1;
    }
    default:
      dwarf_buf_error(buf, "unrecognized DWARF form", -1);
      return 0;
  }
}

// Set *OFFSET to the offset of the entry INDEX in a table of entries of
// ENTRY_SIZE bytes that starts at BASE in a section of SECTION_SIZE bytes.
// Returns 1 on success, 0 if the entry is not inside the section.  The values
// come from the file, so that the sum may overflow.

static int table_entry_offset(uint64_t index, unsigned int entry_size,
                              uint64_t base, size_t section_size,
                              uint64_t *offset) {
  if (entry_size == 0 || base > section_size ||
      index >= (section_size - base) / entry_size) {
    return 0;
  }
  *offset = base + (index * entry_size);
  return 1;
}

// If we can determine the value of a string attribute, set *STRING to
// point to the string.  Return 1 on success, 0 on error.  If we don't
// know the value, we consider that a success, and we don't change
// *STRING.  An error is only reported for some sort of out of range
// offset.

static int resolve_string(const struct dwarf_sections *dwarf_sections,
                          int is_dwarf64, int is_bigendian,
                          uint64_t str_offsets_base, const struct attr_val *val,
                          stacktrail_error_callback error_callback, void *data,
                          const char **string) {
  switch (val->encoding) {
    case ATTR_VAL_STRING:
      *string = val->u.string;
      return 1;

    case ATTR_VAL_STRING_INDEX: {
      uint64_t offset;
      struct dwarf_buf offset_buf;

      if (!table_entry_offset(val->u.uint, is_dwarf64 ? 8 : 4, str_offsets_base,
                              dwarf_sections->size[DEBUG_STR_OFFSETS],
                              &offset)) {
        error_callback(data, "DW_FORM_strx value out of range", 0);
        return 0;
      }

      offset_buf = make_dwarf_buf(
          ".debug_str_offsets", dwarf_sections->data[DEBUG_STR_OFFSETS],
          dwarf_sections->data[DEBUG_STR_OFFSETS] + offset,
          dwarf_sections->size[DEBUG_STR_OFFSETS] - offset, is_bigendian,
          error_callback, data);

      offset = read_offset(&offset_buf, is_dwarf64);
      if (offset >= dwarf_sections->size[DEBUG_STR]) {
        dwarf_buf_error(&offset_buf, "DW_FORM_strx offset out of range", 0);
        return 0;
      }
      *string = (const char *)dwarf_sections->data[DEBUG_STR] + offset;
      return 1;
    }

    default:
      return 1;
  }
}

// Set *ADDRESS to the real address for a ATTR_VAL_ADDRESS_INDEX.
// Return 1 on success, 0 on error.

static int resolve_addr_index(const struct dwarf_sections *dwarf_sections,
                              uint64_t addr_base, int addrsize,
                              int is_bigendian, uint64_t addr_index,
                              stacktrail_error_callback error_callback,
                              void *data, uintptr_t *address) {
  uint64_t offset;
  struct dwarf_buf addr_buf;

  if (!table_entry_offset(addr_index, (unsigned int)addrsize, addr_base,
                          dwarf_sections->size[DEBUG_ADDR], &offset)) {
    error_callback(data, "DW_FORM_addrx value out of range", 0);
    return 0;
  }

  addr_buf = make_dwarf_buf(".debug_addr", dwarf_sections->data[DEBUG_ADDR],
                            dwarf_sections->data[DEBUG_ADDR] + offset,
                            dwarf_sections->size[DEBUG_ADDR] - offset,
                            is_bigendian, error_callback, data);

  *address = (uintptr_t)read_address(&addr_buf, addrsize);
  return 1;
}

// Compare a unit offset against a unit for bsearch.

static int units_search(const void *vkey, const void *ventry) {
  const size_t *key = (const size_t *)vkey;
  const struct unit *entry = *((const struct unit *const *)ventry);
  size_t offset;

  offset = *key;
  if (offset < entry->low_offset) {
    return -1;
  }
  if (offset >= entry->high_offset) {
    return 1;
  }
  return 0;
}

// Find a unit in PU containing OFFSET.

static struct unit *find_unit(struct unit **pu, size_t units_count,
                              size_t offset) {
  struct unit **u;

  // PU can be NULL then, which bsearch does not allow.
  if (units_count == 0) {
    return NULL;
  }
  u = bsearch(&offset, pu, units_count, sizeof(struct unit *), units_search);
  return u == NULL ? NULL : *u;
}

// Compare function_addrs for qsort.  When ranges are nested, make the
// smallest one sort last.

static int function_addrs_compare(const void *v1, const void *v2) {
  const struct function_addrs *a1 = (const struct function_addrs *)v1;
  const struct function_addrs *a2 = (const struct function_addrs *)v2;

  if (a1->low < a2->low) {
    return -1;
  }
  if (a1->low > a2->low) {
    return 1;
  }
  if (a1->high < a2->high) {
    return 1;
  }
  if (a1->high > a2->high) {
    return -1;
  }
  return strcmp(a1->function->name, a2->function->name);
}

// Compare a PC against a function_addrs for bsearch.  We always
// allocate an extra entry at the end of the vector, so that this
// routine can safely look at the next entry.  Note that if there are
// multiple ranges containing PC, which one will be returned is
// unpredictable.  We compensate for that in dwarf_lookup_pc.

static int function_addrs_search(const void *vkey, const void *ventry) {
  const uintptr_t *key = (const uintptr_t *)vkey;
  const struct function_addrs *entry = (const struct function_addrs *)ventry;
  uintptr_t pc;

  pc = *key;
  if (pc < entry->low) {
    return -1;
  }
  if (pc > (entry + 1)->low) {
    return 1;
  }
  return 0;
}

// Adds the address range from LOWPC to HIGHPC of RDATA, a unit or a function,
// to the vector VEC.  add_ranges calls it for each range.  Returns 1 on
// success, 0 on failure.

typedef int (*add_range_fn)(struct stacktrail_state *state, void *rdata,
                            uintptr_t lowpc, uintptr_t highpc,
                            stacktrail_error_callback error_callback,
                            void *data, void *vec);

// Return whether a range starting at LOW is what a discarded section
// leaves behind.  When the linker discards a section, because of
// --gc-sections or because it is a duplicate COMDAT section, the
// debug info that describes the section remains, and the linker
// stores a fixed value where the address of the section was: 0 for
// GNU ld, gold and lld, 1 for GNU ld and lld in .debug_ranges, and -1
// or -2 for lld when it is told to use them.  ZERO is address 0 of
// the file with the base address added.

static int starts_at_discarded_section(uintptr_t low, uintptr_t zero) {
  return (uintptr_t)(low - zero + 2) <= 3;
}

// Add a new compilation unit address range to a vector.  This is
// called via add_ranges.  Returns 1 on success, 0 on failure.

static int add_unit_addr(struct stacktrail_state *state, void *rdata,
                         uintptr_t lowpc, uintptr_t highpc,
                         stacktrail_error_callback error_callback, void *data,
                         void *pvec) {
  struct unit *u = (struct unit *)rdata;
  struct unit_addrs_vector *vec = (struct unit_addrs_vector *)pvec;
  struct unit_addrs *p;

  // Try to merge with the last entry, unless a discarded section left
  // it behind: real code can begin where such a range ends.
  if (vec->count > 0) {
    p = (struct unit_addrs *)vec->vec.base + (vec->count - 1);
    if (lowpc == p->high && u == p->u &&
        !starts_at_discarded_section(p->low, vec->zero)) {
      if (highpc > p->high) {
        p->high = highpc;
      }
      return 1;
    }
  }

  p = ((struct unit_addrs *)stacktrail_vector_grow(
      state, &vec->vec, sizeof(struct unit_addrs), error_callback, data));
  if (p == NULL) {
    return 0;
  }

  p->low = lowpc;
  p->high = highpc;
  p->u = u;

  ++vec->count;

  return 1;
}

// Compare unit_addrs for qsort.  When ranges are nested, make the
// smallest one sort last.

static int unit_addrs_compare(const void *v1, const void *v2) {
  const struct unit_addrs *a1 = (const struct unit_addrs *)v1;
  const struct unit_addrs *a2 = (const struct unit_addrs *)v2;

  if (a1->low < a2->low) {
    return -1;
  }
  if (a1->low > a2->low) {
    return 1;
  }
  if (a1->high < a2->high) {
    return 1;
  }
  if (a1->high > a2->high) {
    return -1;
  }
  if (a1->u->lineoff < a2->u->lineoff) {
    return -1;
  }
  if (a1->u->lineoff > a2->u->lineoff) {
    return 1;
  }
  return 0;
}

// Compare a PC against a unit_addrs for bsearch.  We always allocate
// an extra entry at the end of the vector, so that this routine can
// safely look at the next entry.  Note that if there are multiple
// ranges containing PC, which one will be returned is unpredictable.
// We compensate for that in dwarf_lookup_pc.

static int unit_addrs_search(const void *vkey, const void *ventry) {
  const uintptr_t *key = (const uintptr_t *)vkey;
  const struct unit_addrs *entry = (const struct unit_addrs *)ventry;
  uintptr_t pc;

  pc = *key;
  if (pc < entry->low) {
    return -1;
  }
  if (pc > (entry + 1)->low) {
    return 1;
  }
  return 0;
}

// Append an entry to VEC.  Returns 1 on success, 0 on failure.

static int append_unit_addrs(struct stacktrail_state *state,
                             struct unit_addrs_vector *vec, uintptr_t low,
                             uintptr_t high, struct unit *u,
                             stacktrail_error_callback error_callback,
                             void *data) {
  struct unit_addrs *p;

  p = ((struct unit_addrs *)stacktrail_vector_grow(
      state, &vec->vec, sizeof(struct unit_addrs), error_callback, data));
  if (p == NULL) {
    return 0;
  }

  p->low = low;
  p->high = high;
  p->u = u;

  ++vec->count;

  return 1;
}

// Return whether ADDRESS, which has SIZE bytes in the file, is what a
// discarded section leaves behind.  See starts_at_discarded_section.

static int is_discarded_address(uint64_t address, int size) {
  return address <= 1 || is_highest_address(address, size) ||
         is_highest_address(address + 1, size);
}

// It is possible for the unit_addrs list to contain overlaps, as in
//
//     10: low == 10, high == 20, unit 1
//     11: low == 12, high == 15, unit 2
//     12: low == 20, high == 30, unit 1
//
// In such a case, for pc == 17, a search using unit_addrs_search will
// return entry 11.  However, pc == 17 doesn't fit in that range.  We
// actually want range 10.
//
// These overlaps can occur because of the range merging we do in
// add_unit_addr.  When the linker de-duplicates functions, it can
// leave behind an address range that refers to the address range of
// the retained duplicate.  If the retained duplicate address range is
// merged with others, then after sorting we can see overlapping
// address ranges.  Ranges can be nested several levels deep, several
// ranges can start at the same address, and ranges can partially
// overlap.
//
// See https://github.com/ianlancetaylor/libbacktrace/issues/137.
//
// The search finds the last entry that starts at or before the PC,
// and then looks only at earlier entries that start at the same
// address.  So for every address covered by some range, we want the
// last entry that starts at or before that address to cover it.
//
// To handle this we walk the sorted list once, one start address
// after another, keeping a stack of the ranges that have started,
// most recently started on top.  After the ranges that start at one
// address, the list has a gap up to the next start address.  For
// each part of the gap that is covered by a range on the stack, we
// insert a new entry for that range, preferring the range that
// started most recently.  For nested ranges that is the innermost
// one.  A range that has ended is popped; no range is popped twice,
// so the walk is linear.
//
// A range left behind by a discarded section is not a range of code.
// In a position-independent file it starts at the base address, and
// it can extend over the code at the start of the file.  If we used
// it to fill gaps, any code not covered by debug info would be
// reported as belonging to a function that is not in the program.
// In a running program there is no code at that address, so such a
// range is dropped; a call of a null pointer would get the name of a
// source file otherwise.  A single file can be a firmware image with
// code at address 0: there, the range is kept where it is, but it is
// never used to fill a gap.  A range that ends at or before its start
// covers nothing and is dropped.

static int resolve_unit_addrs_overlap(struct stacktrail_state *state,
                                      stacktrail_error_callback error_callback,
                                      void *data,
                                      struct unit_addrs_vector *addrs_vec) {
  const uintptr_t zero = addrs_vec->zero;
  struct unit_addrs *addrs;
  size_t count;
  size_t kept;
  int found;
  size_t i;
  struct unit_addrs_vector new_vec;
  size_t *stack;
  size_t stack_count;

  addrs = (struct unit_addrs *)addrs_vec->vec.base;
  count = addrs_vec->count;

  // Drop empty and inverted ranges, and those of discarded sections.
  // There is an extra entry at the end of the vector, which moves along.
  kept = 0;
  for (i = 0; i < count; i++) {
    if (addrs[i].high <= addrs[i].low ||
        (!state->file_only &&
         starts_at_discarded_section(addrs[i].low, zero))) {
      continue;
    }
    addrs[kept++] = addrs[i];
  }
  if (kept != count) {
    addrs[kept] = addrs[count];
    count = kept;
    addrs_vec->count = kept;
  }

  // Optimistically assume that overlaps are rare.  A range that ends
  // after the next range ends covers addresses that the search would
  // look for in the next range.
  found = 0;
  for (i = 0; i + 1 < count; i++) {
    if (addrs[i].high > addrs[i + 1].high &&
        !starts_at_discarded_section(addrs[i].low, zero)) {
      found = 1;
      break;
    }
  }
  if (!found) {
    return 1;
  }

  stack = ((size_t *)stacktrail_alloc(state, count * sizeof(size_t),
                                      error_callback, data));
  if (stack == NULL) {
    return 0;
  }
  stack_count = 0;
  memset(&new_vec, 0, sizeof new_vec);
  new_vec.zero = zero;

  i = 0;
  while (i < count) {
    uintptr_t reached;
    uintptr_t next_low;
    size_t j;

    // Copy the ranges that start at this address.  They are sorted
    // with the largest range first.
    reached = addrs[i].high;
    for (j = i; j < count && addrs[j].low == addrs[i].low; j++) {
      if (!append_unit_addrs(state, &new_vec, addrs[j].low, addrs[j].high,
                             addrs[j].u, error_callback, data)) {
        goto fail;
      }
      if (!starts_at_discarded_section(addrs[j].low, zero)) {
        stack[stack_count++] = j;
      }
    }

    // Fill the gap up to the next start address.  There is an
    // extra entry at the end of the vector, so it's always OK to
    // refer to index J.
    next_low = addrs[j].low;
    while (reached < next_low) {
      struct unit_addrs *covering;
      uintptr_t end;

      while (stack_count > 0 && addrs[stack[stack_count - 1]].high <= reached) {
        stack_count--;
      }
      if (stack_count == 0) {
        break;
      }
      covering = &addrs[stack[stack_count - 1]];
      end = covering->high < next_low ? covering->high : next_low;
      if (!append_unit_addrs(state, &new_vec, reached, end, covering->u,
                             error_callback, data)) {
        goto fail;
      }
      reached = end;
    }

    i = j;
  }

  // Add trailing entry.
  if (!append_unit_addrs(state, &new_vec, addrs[count].low, addrs[count].high,
                         NULL, error_callback, data)) {
    goto fail;
  }
  --new_vec.count;

  stacktrail_free(state, stack, count * sizeof(size_t), error_callback, data);
  if (!stacktrail_vector_release(state, &new_vec.vec, error_callback, data)) {
    stacktrail_vector_free(state, &new_vec.vec, error_callback, data);
    return 0;
  }
  stacktrail_vector_free(state, &addrs_vec->vec, error_callback, data);
  *addrs_vec = new_vec;

  return 1;

fail:
  stacktrail_free(state, stack, count * sizeof(size_t), error_callback, data);
  stacktrail_vector_free(state, &new_vec.vec, error_callback, data);
  return 0;
}

// Sort the line vector by PC.  We want a stable sort here to maintain
// the order of lines for the same PC values.  Since the sequence is
// being sorted in place, their addresses cannot be relied on to
// maintain stability.  That is the purpose of the index member.

static int line_compare(const void *v1, const void *v2) {
  const struct line *ln1 = (const struct line *)v1;
  const struct line *ln2 = (const struct line *)v2;

  if (ln1->pc < ln2->pc) {
    return -1;
  }
  if (ln1->pc > ln2->pc) {
    return 1;
  }
  if (ln1->idx < ln2->idx) {
    return -1;
  }
  if (ln1->idx > ln2->idx) {
    return 1;
  }
  return 0;
}

// Find a PC in a line vector.  We always allocate an extra entry at
// the end of the lines vector, so that this routine can safely look
// at the next entry.  Note that when there are multiple mappings for
// the same PC value, this will return the last one.

static int line_search(const void *vkey, const void *ventry) {
  const uintptr_t *key = (const uintptr_t *)vkey;
  const struct line *entry = (const struct line *)ventry;
  uintptr_t pc;

  pc = *key;
  if (pc < entry->pc) {
    return -1;
  }
  if (pc >= (entry + 1)->pc) {
    return 1;
  }
  return 0;
}

// Sort the abbrevs by the abbrev code.  This function is passed to
// both qsort and bsearch.

static int abbrev_compare(const void *v1, const void *v2) {
  const struct abbrev *a1 = (const struct abbrev *)v1;
  const struct abbrev *a2 = (const struct abbrev *)v2;

  if (a1->code < a2->code) {
    return -1;
  }
  if (a1->code > a2->code) {
    return 1;
  }

  // This really shouldn't happen.  It means there are two
  // different abbrevs with the same code, and that means we don't
  // know which one lookup_abbrev should return.
  return 0;
}

// Read the abbreviation table for a compilation unit.  Returns 1 on
// success, 0 on failure.

static int read_abbrevs(struct stacktrail_state *state, uint64_t abbrev_offset,
                        const unsigned char *dwarf_abbrev,
                        size_t dwarf_abbrev_size, int is_bigendian,
                        stacktrail_error_callback error_callback, void *data,
                        struct abbrevs *abbrevs) {
  struct dwarf_buf abbrev_buf;
  struct dwarf_buf count_buf;
  size_t num_abbrevs;

  abbrevs->num_abbrevs = 0;
  abbrevs->abbrevs = NULL;

  if (abbrev_offset >= dwarf_abbrev_size) {
    error_callback(data, "abbrev offset out of range", 0);
    return 0;
  }

  abbrev_buf = make_dwarf_buf(
      ".debug_abbrev", dwarf_abbrev, dwarf_abbrev + abbrev_offset,
      dwarf_abbrev_size - abbrev_offset, is_bigendian, error_callback, data);

  // Count the number of abbrevs in this list.

  count_buf = abbrev_buf;
  num_abbrevs = 0;
  while (read_uleb128(&count_buf) != 0) {
    if (count_buf.reported_underflow) {
      return 0;
    }
    ++num_abbrevs;
    // Skip tag.
    read_uleb128(&count_buf);
    // Skip has_children.
    read_byte(&count_buf);
    // Skip attributes.
    while (read_uleb128(&count_buf) != 0) {
      uint64_t form;

      form = read_uleb128(&count_buf);
      if ((enum dwarf_form)form == DW_FORM_implicit_const) {
        read_sleb128(&count_buf);
      }
    }
    // Skip form of last attribute.
    read_uleb128(&count_buf);
  }

  if (count_buf.reported_underflow) {
    return 0;
  }

  if (num_abbrevs == 0) {
    return 1;
  }

  abbrevs->abbrevs = ((struct abbrev *)stacktrail_alloc(
      state, num_abbrevs * sizeof(struct abbrev), error_callback, data));
  if (abbrevs->abbrevs == NULL) {
    return 0;
  }
  abbrevs->num_abbrevs = num_abbrevs;
  memset(abbrevs->abbrevs, 0, num_abbrevs * sizeof(struct abbrev));

  num_abbrevs = 0;
  while (1) {
    uint64_t code;
    struct abbrev a;
    size_t num_attrs;
    struct attr *attrs;

    if (abbrev_buf.reported_underflow) {
      goto fail;
    }

    code = read_uleb128(&abbrev_buf);
    if (code == 0) {
      break;
    }

    a.code = code;
    a.tag = (enum dwarf_tag)read_uleb128(&abbrev_buf);
    a.has_children = read_byte(&abbrev_buf);

    count_buf = abbrev_buf;
    num_attrs = 0;
    while (read_uleb128(&count_buf) != 0) {
      uint64_t form;

      ++num_attrs;
      form = read_uleb128(&count_buf);
      if ((enum dwarf_form)form == DW_FORM_implicit_const) {
        read_sleb128(&count_buf);
      }
    }

    if (num_attrs == 0) {
      attrs = NULL;
      read_uleb128(&abbrev_buf);
      read_uleb128(&abbrev_buf);
    } else {
      attrs = ((struct attr *)stacktrail_alloc(state, num_attrs * sizeof *attrs,
                                               error_callback, data));
      if (attrs == NULL) {
        goto fail;
      }
      num_attrs = 0;
      while (1) {
        uint64_t name;
        uint64_t form;

        name = read_uleb128(&abbrev_buf);
        form = read_uleb128(&abbrev_buf);
        if (name == 0) {
          break;
        }
        attrs[num_attrs].name = (enum dwarf_attribute)name;
        attrs[num_attrs].form = (enum dwarf_form)form;
        if ((enum dwarf_form)form == DW_FORM_implicit_const) {
          attrs[num_attrs].val = read_sleb128(&abbrev_buf);
        } else {
          attrs[num_attrs].val = 0;
        }
        ++num_attrs;
      }
    }

    a.num_attrs = num_attrs;
    a.attrs = attrs;

    abbrevs->abbrevs[num_abbrevs] = a;
    ++num_abbrevs;
  }

  stacktrail_qsort(abbrevs->abbrevs, abbrevs->num_abbrevs,
                   sizeof(struct abbrev), abbrev_compare);

  return 1;

fail:
  free_abbrevs(state, abbrevs, error_callback, data);
  return 0;
}

// A cache of abbreviation tables, keyed by their offset in the
// .debug_abbrev section.  Compilation units may share abbrev tables:
// tools that rewrite debug info (e.g. dwz, llvm-bolt
// --update-debug-sections) deduplicate identical tables, which can
// leave many thousands of units referring to one table.  Without a
// cache we would parse and allocate that table anew for every unit,
// multiplying memory usage by orders of magnitude.  The cache owns
// the parsed abbrevs; units hold shallow copies.

struct abbrevs_cache_entry {
  // The offset of the table in the .debug_abbrev section.
  uint64_t abbrev_offset;
  // The parsed table.
  struct abbrevs abbrevs;
};

// A growable vector of abbrevs_cache_entry, sorted by
// abbrev_offset.

struct abbrevs_cache {
  // Memory for the entries.
  struct stacktrail_vector vec;
  // The number of entries.
  size_t count;
};

// Read the abbreviations at ABBREV_OFFSET, using CACHE.  On a cache
// miss read them with read_abbrevs and add them to the cache.  The
// abbrevs stored in *ABBREVS are owned by the cache and may be shared
// with other units; the caller must not free them.  They stay valid
// until free_abbrevs_cache.  Returns 1 on success, 0 on failure.

static int read_abbrevs_cached(struct stacktrail_state *state,
                               uint64_t abbrev_offset,
                               const unsigned char *dwarf_abbrev,
                               size_t dwarf_abbrev_size, int is_bigendian,
                               stacktrail_error_callback error_callback,
                               void *data, struct abbrevs_cache *cache,
                               struct abbrevs *abbrevs) {
  struct abbrevs_cache_entry *entries;
  size_t lo;
  size_t hi;
  struct abbrevs parsed;

  // Binary search for ABBREV_OFFSET; if it is not present, LO is the
  // insertion point.
  entries = (struct abbrevs_cache_entry *)cache->vec.base;
  lo = 0;
  hi = cache->count;
  while (lo < hi) {
    size_t mid;

    mid = lo + (hi - lo) / 2;
    if (entries[mid].abbrev_offset < abbrev_offset) {
      lo = mid + 1;
    } else if (entries[mid].abbrev_offset > abbrev_offset) {
      hi = mid;
    } else {
      *abbrevs = entries[mid].abbrevs;
      return 1;
    }
  }

  if (!read_abbrevs(state, abbrev_offset, dwarf_abbrev, dwarf_abbrev_size,
                    is_bigendian, error_callback, data, &parsed)) {
    return 0;
  }

  if (stacktrail_vector_grow(state, &cache->vec,
                             sizeof(struct abbrevs_cache_entry), error_callback,
                             data) == NULL) {
    free_abbrevs(state, &parsed, error_callback, data);
    return 0;
  }

  // Growing the vector may have moved the entries.
  entries = (struct abbrevs_cache_entry *)cache->vec.base;
  memmove(entries + lo + 1, entries + lo,
          (cache->count - lo) * sizeof(struct abbrevs_cache_entry));
  entries[lo].abbrev_offset = abbrev_offset;
  entries[lo].abbrevs = parsed;
  ++cache->count;

  *abbrevs = parsed;
  return 1;
}

// Free the abbrevs at ABBREV_OFFSET, which are in CACHE and which no unit uses.

static void forget_abbrevs(struct stacktrail_state *state,
                           struct abbrevs_cache *cache, uint64_t abbrev_offset,
                           stacktrail_error_callback error_callback,
                           void *data) {
  struct abbrevs_cache_entry *entries;
  size_t i;

  entries = (struct abbrevs_cache_entry *)cache->vec.base;
  i = 0;
  while (entries[i].abbrev_offset != abbrev_offset) {
    ++i;
  }
  free_abbrevs(state, &entries[i].abbrevs, error_callback, data);
  --cache->count;
  memmove(entries + i, entries + i + 1, (cache->count - i) * sizeof *entries);
  cache->vec.size -= sizeof *entries;
  cache->vec.alc += sizeof *entries;
}

// Free the abbrevs held by CACHE.

static void free_abbrevs_cache(struct stacktrail_state *state,
                               struct abbrevs_cache *cache,
                               stacktrail_error_callback error_callback,
                               void *data) {
  struct abbrevs_cache_entry *entries;
  size_t i;

  entries = (struct abbrevs_cache_entry *)cache->vec.base;
  for (i = 0; i < cache->count; i++) {
    free_abbrevs(state, &entries[i].abbrevs, error_callback, data);
  }
  stacktrail_vector_free(state, &cache->vec, error_callback, data);
  cache->count = 0;
}

// Return the abbrev information for an abbrev code.

static const struct abbrev *lookup_abbrev(
    const struct abbrevs *abbrevs, uint64_t code,
    stacktrail_error_callback error_callback, void *data) {
  struct abbrev key;
  void *p;

  // With GCC, where abbrevs are simply numbered in order, we should
  // be able to just look up the entry.
  if (code - 1 < abbrevs->num_abbrevs &&
      abbrevs->abbrevs[code - 1].code == code) {
    return &abbrevs->abbrevs[code - 1];
  }

  // Otherwise we have to search.  bsearch must not get a null pointer, not
  // even for no elements.
  memset(&key, 0, sizeof key);
  key.code = code;
  p = abbrevs->num_abbrevs == 0
          ? NULL
          : bsearch(&key, abbrevs->abbrevs, abbrevs->num_abbrevs,
                    sizeof(struct abbrev), abbrev_compare);
  if (p == NULL) {
    error_callback(data, "invalid abbreviation code", 0);
    return NULL;
  }
  return (const struct abbrev *)p;
}

// This struct is used to gather address range information while
// reading attributes.  We use this while building a mapping from
// address ranges to compilation units and then again while mapping
// from address ranges to function entries.  Normally either
// lowpc/highpc is set or ranges is set.

struct pcrange {
  uintptr_t lowpc;           // The low PC value.
  int have_lowpc;            // Whether a low PC value was found.
  int lowpc_is_addr_index;   // Whether lowpc is in .debug_addr.
  uintptr_t highpc;          // The high PC value.
  int have_highpc;           // Whether a high PC value was found.
  int highpc_is_relative;    // Whether highpc is relative to lowpc.
  int highpc_is_addr_index;  // Whether highpc is in .debug_addr.
  uint64_t ranges;           // Offset in ranges section.
  int have_ranges;           // Whether ranges is valid.
  int ranges_is_index;       // Whether ranges is DW_FORM_rnglistx.
};

// Update PCRANGE from an attribute value.

static void update_pcrange(const struct attr *attr, const struct attr_val *val,
                           struct pcrange *pcrange) {
  switch (attr->name) {
    case DW_AT_low_pc:
      if (val->encoding == ATTR_VAL_ADDRESS) {
        pcrange->lowpc = (uintptr_t)val->u.uint;
        pcrange->have_lowpc = 1;
      } else if (val->encoding == ATTR_VAL_ADDRESS_INDEX) {
        pcrange->lowpc = (uintptr_t)val->u.uint;
        pcrange->have_lowpc = 1;
        pcrange->lowpc_is_addr_index = 1;
      }
      break;

    case DW_AT_high_pc:
      if (val->encoding == ATTR_VAL_ADDRESS) {
        pcrange->highpc = (uintptr_t)val->u.uint;
        pcrange->have_highpc = 1;
      } else if (val->encoding == ATTR_VAL_UINT) {
        pcrange->highpc = (uintptr_t)val->u.uint;
        pcrange->have_highpc = 1;
        pcrange->highpc_is_relative = 1;
      } else if (val->encoding == ATTR_VAL_ADDRESS_INDEX) {
        pcrange->highpc = (uintptr_t)val->u.uint;
        pcrange->have_highpc = 1;
        pcrange->highpc_is_addr_index = 1;
      }
      break;

    case DW_AT_ranges:
      if (val->encoding == ATTR_VAL_UINT ||
          val->encoding == ATTR_VAL_REF_SECTION) {
        pcrange->ranges = val->u.uint;
        pcrange->have_ranges = 1;
      } else if (val->encoding == ATTR_VAL_RNGLISTS_INDEX) {
        pcrange->ranges = val->u.uint;
        pcrange->have_ranges = 1;
        pcrange->ranges_is_index = 1;
      }
      break;

    default:
      break;
  }
}

// Call ADD_RANGE for a low/high PC pair.  Returns 1 on success, 0 on
// error.

static int add_low_high_range(struct stacktrail_state *state,
                              const struct dwarf_sections *dwarf_sections,
                              struct stacktrail_base_address base_address,
                              int is_bigendian, const struct unit *u,
                              const struct pcrange *pcrange,
                              add_range_fn add_range, void *rdata,
                              stacktrail_error_callback error_callback,
                              void *data, void *vec) {
  uintptr_t lowpc;
  uintptr_t highpc;

  lowpc = pcrange->lowpc;
  if (pcrange->lowpc_is_addr_index) {
    if (!resolve_addr_index(dwarf_sections, u->addr_base, u->addrsize,
                            is_bigendian, lowpc, error_callback, data,
                            &lowpc)) {
      return 0;
    }
  }

  highpc = pcrange->highpc;
  if (pcrange->highpc_is_addr_index) {
    if (!resolve_addr_index(dwarf_sections, u->addr_base, u->addrsize,
                            is_bigendian, highpc, error_callback, data,
                            &highpc)) {
      return 0;
    }
  }
  if (pcrange->highpc_is_relative) {
    highpc += lowpc;
  }

  // Add in the base address of the module when recording PC values,
  // so that we can look up the PC directly.
  lowpc = stacktrail_add_base(lowpc, base_address);
  highpc = stacktrail_add_base(highpc, base_address);

  return add_range(state, rdata, lowpc, highpc, error_callback, data, vec);
}

// Call ADD_RANGE for each range read from .debug_ranges, as used in
// DWARF versions 2 through 4.

static int add_ranges_from_ranges(struct stacktrail_state *state,
                                  const struct dwarf_sections *dwarf_sections,
                                  struct stacktrail_base_address base_address,
                                  int is_bigendian, const struct unit *u,
                                  const struct pcrange *pcrange,
                                  add_range_fn add_range, void *rdata,
                                  stacktrail_error_callback error_callback,
                                  void *data, void *vec) {
  uintptr_t base = u->low_pc;
  struct dwarf_buf ranges_buf;

  if (pcrange->ranges >= dwarf_sections->size[DEBUG_RANGES]) {
    error_callback(data, "ranges offset out of range", 0);
    return 0;
  }

  ranges_buf =
      make_dwarf_buf(".debug_ranges", dwarf_sections->data[DEBUG_RANGES],
                     dwarf_sections->data[DEBUG_RANGES] + pcrange->ranges,
                     dwarf_sections->size[DEBUG_RANGES] - pcrange->ranges,
                     is_bigendian, error_callback, data);

  while (1) {
    uint64_t low;
    uint64_t high;

    if (ranges_buf.reported_underflow) {
      return 0;
    }

    low = read_address(&ranges_buf, u->addrsize);
    high = read_address(&ranges_buf, u->addrsize);

    if (low == 0 && high == 0) {
      break;
    }

    if (is_highest_address(low, u->addrsize)) {
      base = (uintptr_t)high;
    } else {
      uintptr_t rl;
      uintptr_t rh;

      rl = stacktrail_add_base((uintptr_t)low + base, base_address);
      rh = stacktrail_add_base((uintptr_t)high + base, base_address);
      if (!add_range(state, rdata, rl, rh, error_callback, data, vec)) {
        return 0;
      }
    }
  }

  if (ranges_buf.reported_underflow) {
    return 0;
  }

  return 1;
}

// Call ADD_RANGE for each range read from .debug_rnglists, as used in
// DWARF version 5.

static int add_ranges_from_rnglists(struct stacktrail_state *state,
                                    const struct dwarf_sections *dwarf_sections,
                                    struct stacktrail_base_address base_address,
                                    int is_bigendian, const struct unit *u,
                                    const struct pcrange *pcrange,
                                    add_range_fn add_range, void *rdata,
                                    stacktrail_error_callback error_callback,
                                    void *data, void *vec) {
  uintptr_t base = u->low_pc;
  uint64_t offset;
  struct dwarf_buf rnglists_buf;

  if (!pcrange->ranges_is_index) {
    offset = pcrange->ranges;
  } else if (!table_entry_offset(
                 pcrange->ranges, u->is_dwarf64 ? 8 : 4, u->rnglists_base,
                 dwarf_sections->size[DEBUG_RNGLISTS], &offset)) {
    error_callback(data, "rnglists index out of range", 0);
    return 0;
  }
  if (offset >= dwarf_sections->size[DEBUG_RNGLISTS]) {
    error_callback(data, "rnglists offset out of range", 0);
    return 0;
  }

  rnglists_buf =
      make_dwarf_buf(".debug_rnglists", dwarf_sections->data[DEBUG_RNGLISTS],
                     dwarf_sections->data[DEBUG_RNGLISTS] + offset,
                     dwarf_sections->size[DEBUG_RNGLISTS] - offset,
                     is_bigendian, error_callback, data);

  if (pcrange->ranges_is_index) {
    offset = read_offset(&rnglists_buf, u->is_dwarf64);
    offset += u->rnglists_base;
    if (offset >= dwarf_sections->size[DEBUG_RNGLISTS]) {
      error_callback(data, "rnglists index offset out of range", 0);
      return 0;
    }
    rnglists_buf.buf = dwarf_sections->data[DEBUG_RNGLISTS] + offset;
    rnglists_buf.left = dwarf_sections->size[DEBUG_RNGLISTS] - offset;
  }

  while (1) {
    unsigned char rle;

    rle = read_byte(&rnglists_buf);
    if (rle == DW_RLE_end_of_list) {
      break;
    }
    switch (rle) {
      case DW_RLE_base_addressx: {
        uint64_t index;

        index = read_uleb128(&rnglists_buf);
        if (!resolve_addr_index(dwarf_sections, u->addr_base, u->addrsize,
                                is_bigendian, index, error_callback, data,
                                &base)) {
          return 0;
        }
      } break;

      case DW_RLE_startx_endx: {
        uint64_t index;
        uintptr_t low;
        uintptr_t high;

        index = read_uleb128(&rnglists_buf);
        if (!resolve_addr_index(dwarf_sections, u->addr_base, u->addrsize,
                                is_bigendian, index, error_callback, data,
                                &low)) {
          return 0;
        }
        index = read_uleb128(&rnglists_buf);
        if (!resolve_addr_index(dwarf_sections, u->addr_base, u->addrsize,
                                is_bigendian, index, error_callback, data,
                                &high)) {
          return 0;
        }
        if (!add_range(state, rdata, stacktrail_add_base(low, base_address),
                       stacktrail_add_base(high, base_address), error_callback,
                       data, vec)) {
          return 0;
        }
      } break;

      case DW_RLE_startx_length: {
        uint64_t index;
        uintptr_t low;
        uintptr_t length;

        index = read_uleb128(&rnglists_buf);
        if (!resolve_addr_index(dwarf_sections, u->addr_base, u->addrsize,
                                is_bigendian, index, error_callback, data,
                                &low)) {
          return 0;
        }
        length = read_uleb128(&rnglists_buf);
        low = stacktrail_add_base(low, base_address);
        if (!add_range(state, rdata, low, low + length, error_callback, data,
                       vec)) {
          return 0;
        }
      } break;

      case DW_RLE_offset_pair: {
        uint64_t low;
        uint64_t high;

        low = read_uleb128(&rnglists_buf);
        high = read_uleb128(&rnglists_buf);
        if (!add_range(state, rdata,
                       stacktrail_add_base(low + base, base_address),
                       stacktrail_add_base(high + base, base_address),
                       error_callback, data, vec)) {
          return 0;
        }
      } break;

      case DW_RLE_base_address:
        base = (uintptr_t)read_address(&rnglists_buf, u->addrsize);
        break;

      case DW_RLE_start_end: {
        uintptr_t low;
        uintptr_t high;

        low = (uintptr_t)read_address(&rnglists_buf, u->addrsize);
        high = (uintptr_t)read_address(&rnglists_buf, u->addrsize);
        if (!add_range(state, rdata, stacktrail_add_base(low, base_address),
                       stacktrail_add_base(high, base_address), error_callback,
                       data, vec)) {
          return 0;
        }
      } break;

      case DW_RLE_start_length: {
        uintptr_t low;
        uintptr_t length;

        low = (uintptr_t)read_address(&rnglists_buf, u->addrsize);
        length = (uintptr_t)read_uleb128(&rnglists_buf);
        low = stacktrail_add_base(low, base_address);
        if (!add_range(state, rdata, low, low + length, error_callback, data,
                       vec)) {
          return 0;
        }
      } break;

      default:
        dwarf_buf_error(&rnglists_buf, "unrecognized DW_RLE value", -1);
        return 0;
    }
  }

  if (rnglists_buf.reported_underflow) {
    return 0;
  }

  return 1;
}

// Call ADD_RANGE for each lowpc/highpc pair in PCRANGE.  RDATA is
// passed to ADD_RANGE, and is either a struct unit * or a struct
// function *.  VEC is the vector we are adding ranges to, and is
// either a struct unit_addrs_vector * or a struct function_vector *.
// Returns 1 on success, 0 on error.

static int add_ranges(struct stacktrail_state *state,
                      const struct dwarf_sections *dwarf_sections,
                      struct stacktrail_base_address base_address,
                      int is_bigendian, const struct unit *u,
                      const struct pcrange *pcrange, add_range_fn add_range,
                      void *rdata, stacktrail_error_callback error_callback,
                      void *data, void *vec) {
  if (pcrange->have_lowpc && pcrange->have_highpc) {
    return add_low_high_range(state, dwarf_sections, base_address, is_bigendian,
                              u, pcrange, add_range, rdata, error_callback,
                              data, vec);
  }

  if (!pcrange->have_ranges) {
    // Did not find any address ranges to add.
    return 1;
  }

  if (u->version < 5) {
    return add_ranges_from_ranges(state, dwarf_sections, base_address,
                                  is_bigendian, u, pcrange, add_range, rdata,
                                  error_callback, data, vec);
  }
  return add_ranges_from_rnglists(state, dwarf_sections, base_address,
                                  is_bigendian, u, pcrange, add_range, rdata,
                                  error_callback, data, vec);
}

// Find the address range covered by a compilation unit, reading from
// UNIT_BUF, adding values to U and appending the ranges to ADDRS.  Returns 1 if
// all data could be read, 0 if there is some error.

static int find_address_ranges(
    struct stacktrail_state *state, struct stacktrail_base_address base_address,
    struct dwarf_buf *unit_buf, const struct dwarf_sections *dwarf_sections,
    int is_bigendian, const struct dwarf_data *altlink,
    stacktrail_error_callback error_callback, void *data, struct unit *u,
    struct unit_addrs_vector *addrs) {
  // How many entries with children are open.
  size_t depth;

  depth = 0;
  while (unit_buf->left > 0) {
    uint64_t code;
    const struct abbrev *abbrev;
    int is_unit;
    struct pcrange pcrange;
    struct attr_val name_val;
    int have_name_val;
    struct attr_val comp_dir_val;
    int have_comp_dir_val;
    size_t i;

    code = read_uleb128(unit_buf);
    if (code == 0) {
      if (depth == 0) {
        return 1;
      }
      --depth;
      continue;
    }

    abbrev = lookup_abbrev(&u->abbrevs, code, error_callback, data);
    if (abbrev == NULL) {
      return 0;
    }

    is_unit = abbrev->tag == DW_TAG_compile_unit ||
              abbrev->tag == DW_TAG_skeleton_unit;

    memset(&pcrange, 0, sizeof pcrange);
    memset(&name_val, 0, sizeof name_val);
    have_name_val = 0;
    memset(&comp_dir_val, 0, sizeof comp_dir_val);
    have_comp_dir_val = 0;
    for (i = 0; i < abbrev->num_attrs; ++i) {
      struct attr_val val;

      if (!read_attribute(abbrev->attrs[i].form, (uint64_t)abbrev->attrs[i].val,
                          unit_buf, u->is_dwarf64, u->version, u->addrsize,
                          dwarf_sections, altlink, &val)) {
        return 0;
      }

      switch (abbrev->attrs[i].name) {
        case DW_AT_low_pc:
        case DW_AT_high_pc:
        case DW_AT_ranges:
          update_pcrange(&abbrev->attrs[i], &val, &pcrange);
          break;

        case DW_AT_stmt_list:
          if (is_unit && (val.encoding == ATTR_VAL_UINT ||
                          val.encoding == ATTR_VAL_REF_SECTION)) {
            u->lineoff = (off_t)val.u.uint;
            u->have_lineoff = 1;
          }
          break;

        case DW_AT_name:
          if (is_unit) {
            name_val = val;
            have_name_val = 1;
          }
          break;

        case DW_AT_comp_dir:
          if (is_unit) {
            comp_dir_val = val;
            have_comp_dir_val = 1;
          }
          break;

        case DW_AT_str_offsets_base:
          if (is_unit && val.encoding == ATTR_VAL_REF_SECTION) {
            u->str_offsets_base = val.u.uint;
          }
          break;

        case DW_AT_addr_base:
          if (is_unit && val.encoding == ATTR_VAL_REF_SECTION) {
            u->addr_base = val.u.uint;
          }
          break;

        case DW_AT_rnglists_base:
          if (is_unit && val.encoding == ATTR_VAL_REF_SECTION) {
            u->rnglists_base = val.u.uint;
          }
          break;

        default:
          break;
      }
    }

    // Resolve strings after we're sure that we have seen
    // DW_AT_str_offsets_base.
    if (have_name_val) {
      if (!resolve_string(dwarf_sections, u->is_dwarf64, is_bigendian,
                          u->str_offsets_base, &name_val, error_callback, data,
                          &u->filename)) {
        return 0;
      }
    }
    if (have_comp_dir_val) {
      if (!resolve_string(dwarf_sections, u->is_dwarf64, is_bigendian,
                          u->str_offsets_base, &comp_dir_val, error_callback,
                          data, &u->comp_dir)) {
        return 0;
      }
    }

    // Resolve the address after we're sure that we have seen DW_AT_addr_base.
    if (is_unit && pcrange.have_lowpc) {
      u->low_pc = pcrange.lowpc;
      if (pcrange.lowpc_is_addr_index &&
          !resolve_addr_index(dwarf_sections, u->addr_base, u->addrsize,
                              is_bigendian, pcrange.lowpc, error_callback, data,
                              &u->low_pc)) {
        return 0;
      }
    }

    if (is_unit || abbrev->tag == DW_TAG_subprogram) {
      if (!add_ranges(state, dwarf_sections, base_address, is_bigendian, u,
                      &pcrange, add_unit_addr, (void *)u, error_callback, data,
                      (void *)addrs)) {
        return 0;
      }

      // If we found the PC range in the DW_TAG_compile_unit or
      // DW_TAG_skeleton_unit, we can stop now.
      if (is_unit && (pcrange.have_ranges ||
                      (pcrange.have_lowpc && pcrange.have_highpc))) {
        return 1;
      }
    }

    if (abbrev->has_children) {
      ++depth;
    }
  }

  return 1;
}

// Read the unit from UNIT_START to INFO->buf, whose content behind the length
// is UNIT_BUF, and append it to UNITS and its addresses to ADDRS.  Returns 1 on
// success, also if the unit is of a kind that has nothing we need, and 0 on
// failure; then UNITS and ADDRS are as before.

static int add_unit(struct stacktrail_state *state,
                    struct stacktrail_base_address base_address,
                    const struct dwarf_sections *dwarf_sections,
                    int is_bigendian, const struct dwarf_data *altlink,
                    const struct dwarf_buf *info,
                    const unsigned char *unit_start, struct dwarf_buf unit_buf,
                    int is_dwarf64, struct abbrevs_cache *abbrevs_cache,
                    struct unit_addrs_vector *addrs,
                    struct unit_vector *units) {
  stacktrail_error_callback const error_callback = info->error_callback;
  void *const data = info->data;
  const struct unit_addrs_vector addrs_before = *addrs;
  const size_t abbrevs_before = abbrevs_cache->count;
  int version;
  int unit_type;
  uint64_t abbrev_offset;
  int addrsize;
  struct unit *u;
  struct unit **pu;

  version = read_uint16(&unit_buf);
  if (version < 2 || version > 5) {
    dwarf_buf_error(&unit_buf, "unrecognized DWARF version", -1);
    return 0;
  }

  addrsize = 0;
  if (version < 5) {
    unit_type = 0;
  } else {
    unit_type = read_byte(&unit_buf);
    if (unit_type == DW_UT_type || unit_type == DW_UT_split_type) {
      // This unit doesn't have anything we need.
      return 1;
    }
    addrsize = read_byte(&unit_buf);
  }

  u = ((struct unit *)stacktrail_alloc(state, sizeof *u, error_callback, data));
  if (u == NULL) {
    return 0;
  }
  memset(u, 0, sizeof *u);

  abbrev_offset = read_offset(&unit_buf, is_dwarf64);
  if (!read_abbrevs_cached(state, abbrev_offset,
                           dwarf_sections->data[DEBUG_ABBREV],
                           dwarf_sections->size[DEBUG_ABBREV], is_bigendian,
                           error_callback, data, abbrevs_cache, &u->abbrevs)) {
    goto fail;
  }

  if (version < 5) {
    addrsize = read_byte(&unit_buf);
  }

  if (unit_type == DW_UT_skeleton || unit_type == DW_UT_split_compile) {
    read_uint64(&unit_buf);  // dwo_id
  }

  // The actual line number mappings will be read as needed.
  u->low_offset = (size_t)(unit_start - info->start);
  u->high_offset = (size_t)(info->buf - info->start);
  u->unit_data = unit_buf.buf;
  u->unit_data_len = unit_buf.left;
  u->unit_data_offset = (size_t)(unit_buf.buf - unit_start);
  u->version = version;
  u->is_dwarf64 = is_dwarf64;
  u->addrsize = addrsize;

  if (!find_address_ranges(state, base_address, &unit_buf, dwarf_sections,
                           is_bigendian, altlink, error_callback, data, u,
                           addrs) ||
      unit_buf.reported_underflow) {
    goto fail;
  }

  pu = ((struct unit **)stacktrail_vector_grow(
      state, &units->vec, sizeof(struct unit *), error_callback, data));
  if (pu == NULL) {
    goto fail;
  }
  *pu = u;
  ++units->count;
  return 1;

fail:
  // Entries are only appended, so the memory of the vector stays.
  addrs->vec.alc += addrs->vec.size - addrs_before.vec.size;
  addrs->vec.size = addrs_before.vec.size;
  addrs->count = addrs_before.count;
  if (abbrevs_cache->count != abbrevs_before) {
    forget_abbrevs(state, abbrevs_cache, abbrev_offset, error_callback, data);
  }
  stacktrail_free(state, u, sizeof *u, error_callback, data);
  return 0;
}

// Build a mapping from address ranges to the compilation units where
// the line number information for that range can be found.  Returns 1
// on success, 0 on failure.
//
// A unit that cannot be read, for example because of its version, is left out.
// Only the first such error is reported: all units of a file can have the same
// one.  It is a failure if there is no other unit, or if the end of a unit is
// not known.

static int build_address_map(struct stacktrail_state *state,
                             struct stacktrail_base_address base_address,
                             const struct dwarf_sections *dwarf_sections,
                             int is_bigendian, const struct dwarf_data *altlink,
                             stacktrail_error_callback error_callback,
                             void *data, struct unit_addrs_vector *addrs,
                             struct unit_vector *units) {
  struct dwarf_buf info;
  int is_incomplete;
  size_t i;
  struct unit **pu;
  struct unit_addrs *pa;
  struct abbrevs_cache abbrevs_cache;

  memset(addrs, 0, sizeof *addrs);
  addrs->zero = stacktrail_add_base((uintptr_t)0, base_address);
  memset(units, 0, sizeof *units);
  memset(&abbrevs_cache, 0, sizeof abbrevs_cache);
  is_incomplete = 0;

  // Read through the .debug_info section.  The .debug_aranges section would
  // be shorter, but gdb and addr2line don't use it either.

  info = make_dwarf_buf(".debug_info", dwarf_sections->data[DEBUG_INFO],
                        dwarf_sections->data[DEBUG_INFO],
                        dwarf_sections->size[DEBUG_INFO], is_bigendian,
                        error_callback, data);

  while (info.left > 0) {
    const unsigned char *const unit_start = info.buf;
    uint64_t len;
    int is_dwarf64;
    struct dwarf_buf unit_buf;

    len = read_initial_length(&info, &is_dwarf64);
    unit_buf = info;
    unit_buf.left = len;

    if (!advance(&info, len) || info.reported_underflow) {
      goto fail;
    }

    if (!add_unit(state, base_address, dwarf_sections, is_bigendian, altlink,
                  &info, unit_start, unit_buf, is_dwarf64, &abbrevs_cache,
                  addrs, units)) {
      is_incomplete = 1;
      info.error_callback = stacktrail_ignore_error;
    }
  }
  if (is_incomplete && units->count == 0) {
    goto fail;
  }

  // Add a trailing addrs entry, but don't include it in addrs->count.
  pa = ((struct unit_addrs *)stacktrail_vector_grow(
      state, &addrs->vec, sizeof(struct unit_addrs), error_callback, data));
  if (pa == NULL) {
    goto fail;
  }
  pa->low = UINTPTR_MAX;
  pa->high = pa->low;
  pa->u = NULL;

  if (!stacktrail_vector_release(state, &addrs->vec, error_callback, data) ||
      !stacktrail_vector_release(state, &units->vec, error_callback, data)) {
    goto fail;
  }

  stacktrail_qsort((struct unit_addrs *)addrs->vec.base, addrs->count,
                   sizeof(struct unit_addrs), unit_addrs_compare);
  if (!resolve_unit_addrs_overlap(state, error_callback, data, addrs)) {
    goto fail;
  }

  // No qsort for units required, already sorted.

  // The units hold shallow copies of the cached abbrevs; the abbrevs
  // themselves are intentionally kept as long as STATE.
  // Release just the cache bookkeeping vector.
  stacktrail_vector_free(state, &abbrevs_cache.vec, error_callback, data);
  return 1;

fail:
  free_abbrevs_cache(state, &abbrevs_cache, error_callback, data);
  pu = (struct unit **)units->vec.base;
  for (i = 0; i < units->count; i++) {
    stacktrail_free(state, pu[i], sizeof **pu, error_callback, data);
  }
  // Both can have memory without an entry that counts.
  stacktrail_vector_free(state, &units->vec, error_callback, data);
  stacktrail_vector_free(state, &addrs->vec, error_callback, data);
  addrs->count = 0;
  units->count = 0;
  return 0;
}

// Add a new mapping to the vector of line mappings that we are
// building.  Returns 1 on success, 0 on failure.

static int add_line(struct stacktrail_state *state,
                    const struct dwarf_data *ddata, uintptr_t pc,
                    const char *filename, int lineno, int disc,
                    stacktrail_error_callback error_callback, void *data,
                    struct line_vector *vec) {
  struct line *ln;

  // Add in the base address here, so that we can look up the PC
  // directly.
  pc = stacktrail_add_base(pc, ddata->base_address);

  // If we are adding the same mapping, ignore it.  This can happen
  // when using discriminators.
  if (vec->count > 0) {
    ln = (struct line *)vec->vec.base + (vec->count - 1);
    if (pc == ln->pc && filename == ln->filename && lineno == ln->lineno) {
      // We only care about the discriminator if moredata is true.
      if (!state->moredata) {
        return 1;
      }
      if (disc == ln->disc) {
        return 1;
      }
    }
  }

  ln = ((struct line *)stacktrail_vector_grow(
      state, &vec->vec, sizeof(struct line), error_callback, data));
  if (ln == NULL) {
    return 0;
  }

  ln->pc = pc;
  ln->filename = filename;
  ln->lineno = lineno;
  ln->disc = disc;
  ln->idx = (int)vec->count;

  ++vec->count;

  return 1;
}

// Note in VEC that the lines of a sequence end at PC.  Returns 1 on success, 0
// on failure.

static int add_line_end(struct stacktrail_state *state,
                        const struct dwarf_data *ddata, uintptr_t pc,
                        stacktrail_error_callback error_callback, void *data,
                        struct line_vector *vec) {
  struct line *ln;

  ln = ((struct line *)stacktrail_vector_grow(
      state, &vec->vec, sizeof(struct line), error_callback, data));
  if (ln == NULL) {
    return 0;
  }

  memset(ln, 0, sizeof *ln);
  ln->pc = stacktrail_add_base(pc, ddata->base_address);
  ln->idx = -1;

  ++vec->count;

  return 1;
}

// Return memory for COUNT names of a line header, all NULL, or NULL on an
// allocation failure.

static struct line_path *alloc_line_paths(
    struct stacktrail_state *state, size_t count,
    stacktrail_error_callback error_callback, void *data) {
  struct line_path *paths;

  if (count > SIZE_MAX / sizeof *paths) {
    error_callback(data, "too many names in line number program header", 0);
    return NULL;
  }
  paths = ((struct line_path *)stacktrail_alloc(state, count * sizeof *paths,
                                                error_callback, data));
  if (paths != NULL) {
    memset(paths, 0, count * sizeof *paths);
  }
  return paths;
}

// Release the names in the COUNT entries of PATHS that have memory of their
// own.  PATHS can be NULL.

static void free_line_names(struct stacktrail_state *state,
                            const struct line_path *paths, size_t count,
                            stacktrail_error_callback error_callback,
                            void *data) {
  size_t i;

  if (paths == NULL) {
    return;
  }
  for (i = 0; i < count; i++) {
    if (paths[i].is_allocated) {
      stacktrail_free(state, (void *)(uintptr_t)paths[i].name,
                      strlen(paths[i].name) + 1, error_callback, data);
    }
  }
}

// Release the arrays of HDR and the names of the directories, to which nothing
// refers.  The names of the files stay: they belong to the lines and functions
// of the unit, which refer to them as long as the state exists.

static void free_line_header(struct stacktrail_state *state,
                             const struct line_header *hdr,
                             stacktrail_error_callback error_callback,
                             void *data) {
  free_line_names(state, hdr->dirs, hdr->dirs_count, error_callback, data);
  stacktrail_free(state, hdr->dirs, hdr->dirs_count * sizeof *hdr->dirs,
                  error_callback, data);
  stacktrail_free(
      state, hdr->filenames,
      (hdr->filenames_alc != 0 ? hdr->filenames_alc : hdr->filenames_count) *
          sizeof *hdr->filenames,
      error_callback, data);
}

// Return DIR and NAME with a slash in between, in memory from stacktrail_alloc,
// or NULL on an allocation failure.  The separator is a slash on DOS-based file
// systems too, also if the names use backslashes.

static char *join_path(struct stacktrail_state *state, const char *dir,
                       const char *name,
                       stacktrail_error_callback error_callback, void *data) {
  const size_t dir_len = strlen(dir);
  const size_t name_len = strlen(name);
  char *path = (char *)stacktrail_alloc(state, dir_len + name_len + 2,
                                        error_callback, data);

  if (path == NULL) {
    return NULL;
  }
  memcpy(path, dir, dir_len + 1);
  path[dir_len] = '/';
  memcpy(path + dir_len + 1, name, name_len + 1);
  return path;
}

// Set *PATH to NAME in the directory DIR, or to NAME itself if DIR is NULL.
// The caller owns the name if it is allocated.  Returns 1 on success, 0 on an
// allocation failure.

static int set_line_path(struct stacktrail_state *state, const char *dir,
                         const char *name, struct line_path *path,
                         stacktrail_error_callback error_callback, void *data) {
  path->name =
      dir == NULL ? name : join_path(state, dir, name, error_callback, data);
  path->is_allocated = dir != NULL && path->name != NULL;
  return dir == NULL || path->name != NULL;
}

// Return the directory in front of NAME, which U names without another
// directory, or NULL if NAME stays as it is.  A relative compilation directory,
// as from -ffile-prefix-map, is left alone.

static const char *comp_dir_of(const struct unit *u, const char *name) {
  if (IS_ABSOLUTE_PATH(name) || u->comp_dir == NULL ||
      !IS_ABSOLUTE_PATH(u->comp_dir)) {
    return NULL;
  }
  return u->comp_dir;
}

// Read the directories and file names for a line header for versions
// 2 to 4, setting fields in HDR.  Return 1 on success, 0 on failure.

static int read_v2_paths(struct stacktrail_state *state, const struct unit *u,
                         struct dwarf_buf *hdr_buf, struct line_header *hdr) {
  struct dwarf_buf count_buf;
  size_t i;

  // Count the number of directory entries.
  hdr->dirs_count = 0;
  count_buf = *hdr_buf;
  while (count_buf.left > 0 && *count_buf.buf != '\0') {
    if (read_string(&count_buf) == NULL) {
      return 0;
    }
    ++hdr->dirs_count;
  }

  // The index of the first entry in the list of directories is 1.  Index 0 is
  // used for the current directory of the compilation.  To simplify index
  // handling, we set entry 0 to the compilation unit directory.
  ++hdr->dirs_count;
  hdr->dirs = alloc_line_paths(state, hdr->dirs_count, hdr_buf->error_callback,
                               hdr_buf->data);
  if (hdr->dirs == NULL) {
    return 0;
  }

  hdr->dirs[0].name = u->comp_dir;
  i = 1;
  while (hdr_buf->left > 0 && *hdr_buf->buf != '\0') {
    const char *dir;

    dir = read_string(hdr_buf);
    if (dir == NULL ||
        !set_line_path(state, comp_dir_of(u, dir), dir, &hdr->dirs[i],
                       hdr_buf->error_callback, hdr_buf->data)) {
      return 0;
    }
    ++i;
  }
  if (!advance(hdr_buf, 1)) {
    return 0;
  }

  // Count the number of file entries.
  hdr->filenames_count = 0;
  count_buf = *hdr_buf;
  while (count_buf.left > 0 && *count_buf.buf != '\0') {
    if (read_string(&count_buf) == NULL) {
      return 0;
    }
    // The directory, the modification time and the size.
    read_uleb128(&count_buf);
    read_uleb128(&count_buf);
    read_uleb128(&count_buf);
    if (count_buf.reported_underflow) {
      return 0;
    }
    ++hdr->filenames_count;
  }

  // The index of the first entry in the list of file names is 1.  Index 0 is
  // used for the DW_AT_name of the compilation unit.  To simplify index
  // handling, we set entry 0 to the compilation unit file name.
  ++hdr->filenames_count;
  hdr->filenames = alloc_line_paths(state, hdr->filenames_count,
                                    hdr_buf->error_callback, hdr_buf->data);
  if (hdr->filenames == NULL) {
    return 0;
  }
  hdr->filenames[0].name = u->filename;
  i = 1;
  while (hdr_buf->left > 0 && *hdr_buf->buf != '\0') {
    const char *filename;
    const char *dir;
    uint64_t dir_index;

    filename = read_string(hdr_buf);
    if (filename == NULL) {
      return 0;
    }
    dir_index = read_uleb128(hdr_buf);
    if (IS_ABSOLUTE_PATH(filename)) {
      dir = NULL;
    } else if (dir_index < hdr->dirs_count) {
      dir = hdr->dirs[dir_index].name;
    } else {
      dwarf_buf_error(hdr_buf,
                      ("invalid directory index in "
                       "line number program header"),
                      0);
      return 0;
    }
    if (!set_line_path(state, dir, filename, &hdr->filenames[i],
                       hdr_buf->error_callback, hdr_buf->data)) {
      return 0;
    }

    // Ignore the modification time and size.
    read_uleb128(hdr_buf);
    read_uleb128(hdr_buf);

    ++i;
  }

  return 1;
}

// Read a single version 5 LNCT entry for a directory or file name in a
// line header.  Sets *STRING to the resulting name, ignoring other
// data.  IS_DWARF64 is the format of the line table, which can differ from
// the one of U: GCC writes 64-bit units, and the GNU assembler 32-bit line
// tables for them.  Return 1 on success, 0 on failure.

static int read_lnct(struct stacktrail_state *state,
                     const struct dwarf_data *ddata, const struct unit *u,
                     int is_dwarf64, struct dwarf_buf *hdr_buf,
                     const struct line_header *hdr, size_t formats_count,
                     const struct line_header_format *formats,
                     struct line_path *result) {
  size_t i;
  const char *dir;
  const char *path;

  dir = NULL;
  path = NULL;
  for (i = 0; i < formats_count; i++) {
    struct attr_val val;

    if (!read_attribute(formats[i].form, 0, hdr_buf, is_dwarf64, u->version,
                        hdr->addrsize, &ddata->dwarf_sections, ddata->altlink,
                        &val)) {
      return 0;
    }
    switch (formats[i].lnct) {
      case DW_LNCT_path:
        // An index refers to the table of string offsets of the unit.
        if (!resolve_string(&ddata->dwarf_sections, u->is_dwarf64,
                            ddata->is_bigendian, u->str_offsets_base, &val,
                            hdr_buf->error_callback, hdr_buf->data, &path)) {
          return 0;
        }
        break;
      case DW_LNCT_directory_index:
        if (val.encoding == ATTR_VAL_UINT) {
          if (val.u.uint >= hdr->dirs_count) {
            dwarf_buf_error(hdr_buf,
                            ("invalid directory index in "
                             "line number program header"),
                            0);
            return 0;
          }
          dir = hdr->dirs[val.u.uint].name;
        }
        break;
      default:
        // We don't care about timestamps or sizes or hashes.
        break;
    }
  }

  if (path == NULL) {
    dwarf_buf_error(hdr_buf, "missing file name in line number program header",
                    0);
    return 0;
  }

  // An absolute path is complete; don't put the directory in front
  // of it.
  if (dir == NULL || IS_ABSOLUTE_PATH(path)) {
    dir = comp_dir_of(u, path);
  }
  return set_line_path(state, dir, path, result, hdr_buf->error_callback,
                       hdr_buf->data);
}

// Read a set of DWARF 5 line header format entries, setting *PCOUNT
// and *PPATHS.  Return 1 on success, 0 on failure.

static int read_line_header_format_entries(
    struct stacktrail_state *state, const struct dwarf_data *ddata,
    const struct unit *u, int is_dwarf64, struct dwarf_buf *hdr_buf,
    const struct line_header *hdr, size_t *pcount, struct line_path **ppaths) {
  size_t formats_count;
  struct line_header_format *formats;
  size_t paths_count;
  struct line_path *paths;
  size_t i;
  int ret;

  formats_count = read_byte(hdr_buf);
  if (formats_count == 0) {
    formats = NULL;
  } else {
    formats = ((struct line_header_format *)stacktrail_alloc(
        state, (formats_count * sizeof(struct line_header_format)),
        hdr_buf->error_callback, hdr_buf->data));
    if (formats == NULL) {
      return 0;
    }

    for (i = 0; i < formats_count; i++) {
      formats[i].lnct = (int)read_uleb128(hdr_buf);
      formats[i].form = (enum dwarf_form)read_uleb128(hdr_buf);
    }
  }

  paths_count = read_uleb128(hdr_buf);
  if (paths_count == 0) {
    *pcount = 0;
    *ppaths = NULL;
    ret = 1;
    goto exit;
  }
  if (paths_count > hdr_buf->left) {
    // Every entry takes one byte at least.
    dwarf_buf_error(hdr_buf, "too many entries in line number program header",
                    0);
    ret = 0;
    goto exit;
  }

  paths = alloc_line_paths(state, paths_count, hdr_buf->error_callback,
                           hdr_buf->data);
  if (paths == NULL) {
    ret = 0;
    goto exit;
  }
  for (i = 0; i < paths_count; i++) {
    if (!read_lnct(state, ddata, u, is_dwarf64, hdr_buf, hdr, formats_count,
                   formats, &paths[i])) {
      free_line_names(state, paths, i, hdr_buf->error_callback, hdr_buf->data);
      stacktrail_free(state, paths, paths_count * sizeof *paths,
                      hdr_buf->error_callback, hdr_buf->data);
      ret = 0;
      goto exit;
    }
  }

  *pcount = paths_count;
  *ppaths = paths;

  ret = 1;

exit:
  if (formats != NULL) {
    stacktrail_free(state, formats,
                    formats_count * sizeof(struct line_header_format),
                    hdr_buf->error_callback, hdr_buf->data);
  }

  return ret;
}

// Read the line header.  Return 1 on success, 0 on failure.

static int read_line_header(struct stacktrail_state *state,
                            const struct dwarf_data *ddata,
                            const struct unit *u, int is_dwarf64,
                            struct dwarf_buf *line_buf,
                            struct line_header *hdr) {
  uint64_t hdrlen;
  struct dwarf_buf hdr_buf;

  hdr->version = read_uint16(line_buf);
  if (hdr->version < 2 || hdr->version > 5) {
    dwarf_buf_error(line_buf, "unsupported line number version", -1);
    return 0;
  }

  if (hdr->version < 5) {
    hdr->addrsize = u->addrsize;
  } else {
    hdr->addrsize = read_byte(line_buf);
    // We could support a non-zero segment_selector_size but I doubt
    // we'll ever see it.
    if (read_byte(line_buf) != 0) {
      dwarf_buf_error(line_buf, "non-zero segment_selector_size not supported",
                      -1);
      return 0;
    }
  }

  hdrlen = read_offset(line_buf, is_dwarf64);

  hdr_buf = *line_buf;
  hdr_buf.left = hdrlen;

  if (!advance(line_buf, hdrlen)) {
    return 0;
  }

  hdr->min_insn_len = read_byte(&hdr_buf);
  if (hdr->version < 4) {
    hdr->max_ops_per_insn = 1;
  } else {
    hdr->max_ops_per_insn = read_byte(&hdr_buf);
    if (hdr->max_ops_per_insn == 0) {
      // Not valid, but harmless when taken as the usual value.
      hdr->max_ops_per_insn = 1;
    }
  }

  // We don't care about default_is_stmt.
  read_byte(&hdr_buf);

  hdr->line_base = read_sbyte(&hdr_buf);
  hdr->line_range = read_byte(&hdr_buf);
  if (hdr->line_range == 0) {
    dwarf_buf_error(&hdr_buf,
                    "invalid line range in line number program header", 0);
    return 0;
  }

  hdr->opcode_base = read_byte(&hdr_buf);
  hdr->opcode_lengths = hdr_buf.buf;
  if (!advance(&hdr_buf, hdr->opcode_base - 1)) {
    return 0;
  }

  if (hdr->version < 5) {
    if (!read_v2_paths(state, u, &hdr_buf, hdr)) {
      return 0;
    }
  } else {
    if (!read_line_header_format_entries(state, ddata, u, is_dwarf64, &hdr_buf,
                                         hdr, &hdr->dirs_count, &hdr->dirs)) {
      return 0;
    }
    if (!read_line_header_format_entries(state, ddata, u, is_dwarf64, &hdr_buf,
                                         hdr, &hdr->filenames_count,
                                         &hdr->filenames)) {
      return 0;
    }
  }

  if (hdr_buf.reported_underflow) {
    return 0;
  }

  return 1;
}

// Return LINENO + DELTA.  Both may come from a corrupt file, so that the sum
// wraps around instead of overflowing.

static int add_to_lineno(int lineno, int64_t delta) {
  return (int)((unsigned int)lineno + (unsigned int)delta);
}

// Read the arguments of DW_LNE_define_file, and append the file to the list of
// HDR.  Returns 1 on success, 0 on failure.

static int read_defined_file(struct stacktrail_state *state,
                             struct dwarf_buf *line_buf,
                             struct line_header *hdr) {
  const char *filename;
  const char *dir;
  uint64_t dir_index;

  filename = read_string(line_buf);
  if (filename == NULL) {
    return 0;
  }
  dir_index = read_uleb128(line_buf);
  // Ignore the time and the length.
  read_uleb128(line_buf);
  read_uleb128(line_buf);

  // Without a compilation directory, the name stays as it is.
  if (IS_ABSOLUTE_PATH(filename)) {
    dir = NULL;
  } else if (dir_index < hdr->dirs_count) {
    dir = hdr->dirs[dir_index].name;
  } else {
    dwarf_buf_error(line_buf,
                    ("invalid directory index "
                     "in line number program"),
                    0);
    return 0;
  }

  if (hdr->filenames_count >= hdr->filenames_alc) {
    const size_t alc = (2 * hdr->filenames_count) + 8;
    struct line_path *filenames;

    filenames =
        alloc_line_paths(state, alc, line_buf->error_callback, line_buf->data);
    if (filenames == NULL) {
      return 0;
    }
    if (hdr->filenames_count > 0) {
      memcpy(filenames, hdr->filenames,
             hdr->filenames_count * sizeof *filenames);
    }
    stacktrail_free(
        state, hdr->filenames,
        (hdr->filenames_alc != 0 ? hdr->filenames_alc : hdr->filenames_count) *
            sizeof *filenames,
        line_buf->error_callback, line_buf->data);
    hdr->filenames = filenames;
    hdr->filenames_alc = alc;
  }
  if (!set_line_path(state, dir, filename,
                     &hdr->filenames[hdr->filenames_count],
                     line_buf->error_callback, line_buf->data)) {
    return 0;
  }
  ++hdr->filenames_count;
  return 1;
}

// Advance *ADDRESS and *OP_INDEX by OP_COUNT operations.  Only a whole
// instruction changes the address.

static void advance_address(const struct line_header *hdr, uint64_t op_count,
                            uint64_t *address, unsigned int *op_index) {
  uint64_t operations;

  operations = *op_index + op_count;
  *address += hdr->min_insn_len * (operations / hdr->max_ops_per_insn);
  *op_index = (unsigned int)(operations % hdr->max_ops_per_insn);
}

// Read the line program, adding line mappings to VEC.  Return 1 on
// success, 0 on failure.

static int read_line_program(struct stacktrail_state *state,
                             const struct dwarf_data *ddata,
                             struct line_header *hdr,
                             struct dwarf_buf *line_buf,
                             struct line_vector *vec) {
  uint64_t address;
  unsigned int op_index;
  const char *filename;
  int lineno;
  unsigned int disc;
  int have_address;
  int discarded;
  size_t sequence_start;

  address = 0;
  op_index = 0;
  // Whether the current sequence has set its address, and whether it belongs
  // to a section that the linker discarded.  The lines of such a sequence
  // would mix with those of the code at the start of a position-independent
  // file.
  have_address = 0;
  discarded = 0;
  // The number of lines before the current sequence.
  sequence_start = vec->count;
  filename = hdr->filenames_count > 1 ? hdr->filenames[1].name : "";
  lineno = 1;
  disc = 0;
  while (line_buf->left > 0) {
    unsigned int op;

    op = read_byte(line_buf);
    if (op >= hdr->opcode_base) {
      unsigned int op_count;

      // Special opcode.
      op -= hdr->opcode_base;
      op_count = op / hdr->line_range;
      advance_address(hdr, op_count, &address, &op_index);
      lineno =
          add_to_lineno(lineno, hdr->line_base + (int)(op % hdr->line_range));
      if (!discarded &&
          !add_line(state, ddata, address, filename, lineno, (int)disc,
                    line_buf->error_callback, line_buf->data, vec)) {
        return 0;
      }
      disc = 0;
    } else if (op == DW_LNS_extended_op) {
      uint64_t len;

      len = read_uleb128(line_buf);
      op = read_byte(line_buf);
      switch (op) {
        case DW_LNE_end_sequence:
          // The unit can go on behind the sequence, with code that has no
          // lines.  The last line does not count for that.
          if (vec->count > sequence_start &&
              !add_line_end(state, ddata, address, line_buf->error_callback,
                            line_buf->data, vec)) {
            return 0;
          }
          sequence_start = vec->count;
          address = 0;
          op_index = 0;
          filename = hdr->filenames_count > 1 ? hdr->filenames[1].name : "";
          lineno = 1;
          disc = 0;
          have_address = 0;
          discarded = 0;
          break;
        case DW_LNE_set_address:
          address = read_address(line_buf, hdr->addrsize);
          op_index = 0;
          if (!have_address) {
            have_address = 1;
            discarded = is_discarded_address(address, hdr->addrsize);
          }
          break;
        case DW_LNE_define_file:
          if (!read_defined_file(state, line_buf, hdr)) {
            return 0;
          }
          break;
        case DW_LNE_set_discriminator:
          disc = (unsigned int)read_uleb128(line_buf);
          break;
        default:
          if (!advance(line_buf, len - 1)) {
            return 0;
          }
          break;
      }
    } else {
      switch (op) {
        case DW_LNS_copy:
          if (!discarded &&
              !add_line(state, ddata, address, filename, lineno, (int)disc,
                        line_buf->error_callback, line_buf->data, vec)) {
            return 0;
          }
          disc = 0;
          break;
        case DW_LNS_advance_pc: {
          uint64_t op_count;

          op_count = read_uleb128(line_buf);
          advance_address(hdr, op_count, &address, &op_index);
        } break;
        case DW_LNS_advance_line:
          lineno = add_to_lineno(lineno, read_sleb128(line_buf));
          break;
        case DW_LNS_set_file: {
          uint64_t fileno;

          fileno = read_uleb128(line_buf);
          if (fileno >= hdr->filenames_count) {
            dwarf_buf_error(line_buf,
                            ("invalid file number in "
                             "line number program"),
                            0);
            return 0;
          }
          filename = hdr->filenames[fileno].name;
        } break;
        case DW_LNS_set_column:
          read_uleb128(line_buf);
          break;
        case DW_LNS_negate_stmt:
          break;
        case DW_LNS_set_basic_block:
          break;
        case DW_LNS_const_add_pc: {
          unsigned int op_count;

          op = 255 - hdr->opcode_base;
          op_count = op / hdr->line_range;
          advance_address(hdr, op_count, &address, &op_index);
        } break;
        case DW_LNS_fixed_advance_pc:
          address += read_uint16(line_buf);
          op_index = 0;
          break;
        case DW_LNS_set_prologue_end:
          break;
        case DW_LNS_set_epilogue_begin:
          break;
        case DW_LNS_set_isa:
          read_uleb128(line_buf);
          break;
        default: {
          unsigned int i;

          for (i = hdr->opcode_lengths[op - 1]; i > 0; --i) {
            read_uleb128(line_buf);
          }
        } break;
      }
    }
  }

  return 1;
}

// Read the line number information for a compilation unit.  Returns 1 on
// success; the caller must then release HDR with free_line_header.  Returns 0
// on failure, with nothing to release.

static int read_line_info(struct stacktrail_state *state,
                          const struct dwarf_data *ddata,
                          stacktrail_error_callback error_callback, void *data,
                          const struct unit *u, struct line_header *hdr,
                          struct line **lines, size_t *lines_count) {
  struct line_vector vec;
  struct dwarf_buf line_buf;
  uint64_t len;
  int is_dwarf64;
  struct line *ln;

  memset(&vec.vec, 0, sizeof vec.vec);
  vec.count = 0;

  memset(hdr, 0, sizeof *hdr);

  if (!u->have_lineoff) {
    // Not an error: the attribute is optional.
    goto fail;
  }

  if (u->lineoff != (off_t)(size_t)u->lineoff ||
      (size_t)u->lineoff >= ddata->dwarf_sections.size[DEBUG_LINE]) {
    error_callback(data, "unit line offset out of range", 0);
    goto fail;
  }

  line_buf = make_dwarf_buf(
      ".debug_line", ddata->dwarf_sections.data[DEBUG_LINE],
      ddata->dwarf_sections.data[DEBUG_LINE] + u->lineoff,
      ddata->dwarf_sections.size[DEBUG_LINE] - (size_t)u->lineoff,
      ddata->is_bigendian, error_callback, data);

  len = read_initial_length(&line_buf, &is_dwarf64);
  if (!require(&line_buf, len)) {
    goto fail;
  }
  line_buf.left = len;

  if (!read_line_header(state, ddata, u, is_dwarf64, &line_buf, hdr)) {
    goto fail;
  }

  if (!read_line_program(state, ddata, hdr, &line_buf, &vec)) {
    goto fail;
  }

  if (line_buf.reported_underflow) {
    goto fail;
  }

  if (vec.count == 0) {
    // This is not a failure in the sense of generating an error,
    // but it is a failure in that sense that we have no useful
    // information.
    goto fail;
  }

  // Allocate one extra entry at the end.
  ln = ((struct line *)stacktrail_vector_grow(
      state, &vec.vec, sizeof(struct line), error_callback, data));
  if (ln == NULL) {
    goto fail;
  }
  ln->pc = UINTPTR_MAX;
  ln->filename = NULL;
  ln->lineno = 0;
  ln->disc = 0;
  ln->idx = 0;

  if (!stacktrail_vector_release(state, &vec.vec, error_callback, data)) {
    goto fail;
  }

  ln = (struct line *)vec.vec.base;
  stacktrail_qsort(ln, vec.count, sizeof(struct line), line_compare);

  *lines = ln;
  *lines_count = vec.count;

  return 1;

fail:
  stacktrail_vector_free(state, &vec.vec, error_callback, data);
  free_line_names(state, hdr->filenames, hdr->filenames_count, error_callback,
                  data);
  free_line_header(state, hdr, error_callback, data);
  return 0;
}

static const char *read_referenced_name(
    struct dwarf_data *ddata, struct unit *u, uint64_t offset,
    stacktrail_error_callback error_callback, void *data, int *decl_lineno,
    int *references_left);

// Read the name of a function from a DIE referenced by ATTR with VAL.
// This sets *DECL_LINENO to the decl_line attribute of the DIE if
// available.  *REFERENCES_LEFT is the number of references that may still be
// followed.

static const char *read_referenced_name_from_attr(
    struct dwarf_data *ddata, struct unit *u, const struct attr *attr,
    const struct attr_val *val, stacktrail_error_callback error_callback,
    void *data, int *decl_lineno, int *references_left) {
  if (*references_left <= 0) {
    error_callback(data, "too many abstract origins or specifications", 0);
    return NULL;
  }
  --*references_left;

  switch (attr->name) {
    case DW_AT_abstract_origin:
    case DW_AT_specification:
      break;
    default:
      return NULL;
  }

  if (attr->form == DW_FORM_ref_sig8) {
    return NULL;
  }

  if (val->encoding == ATTR_VAL_REF_INFO) {
    struct unit *unit =
        find_unit(ddata->units, ddata->units_count, val->u.uint);
    if (unit == NULL) {
      return NULL;
    }

    uint64_t offset = val->u.uint - unit->low_offset;
    return read_referenced_name(ddata, unit, offset, error_callback, data,
                                decl_lineno, references_left);
  }

  if (val->encoding == ATTR_VAL_UINT || val->encoding == ATTR_VAL_REF_UNIT) {
    return read_referenced_name(ddata, u, val->u.uint, error_callback, data,
                                decl_lineno, references_left);
  }

  if (val->encoding == ATTR_VAL_REF_ALT_INFO) {
    struct unit *alt_unit = find_unit(ddata->altlink->units,
                                      ddata->altlink->units_count, val->u.uint);
    if (alt_unit == NULL) {
      return NULL;
    }

    uint64_t offset = val->u.uint - alt_unit->low_offset;
    return read_referenced_name(ddata->altlink, alt_unit, offset,
                                error_callback, data, decl_lineno,
                                references_left);
  }

  return NULL;
}

// Read the name of a function from a DIE referenced by a
// DW_AT_abstract_origin or DW_AT_specification tag, following such a
// tag in that DIE in turn.  OFFSET is within the same compilation
// unit.  This sets *DECL_LINENO to the function's decl_line attribute
// if available.

static const char *read_referenced_name(
    struct dwarf_data *ddata, struct unit *u, uint64_t offset,
    stacktrail_error_callback error_callback, void *data, int *decl_lineno,
    int *references_left) {
  struct dwarf_buf unit_buf;
  uint64_t code;
  const struct abbrev *abbrev;
  const char *ret;
  int have_linkage_name;
  int have_decl_lineno;
  size_t i;

  // OFFSET is from the start of the data for this compilation unit.
  // U->unit_data is the data, but it starts U->unit_data_offset bytes
  // from the beginning.

  if (offset < u->unit_data_offset ||
      offset - u->unit_data_offset >= u->unit_data_len) {
    error_callback(data, "abstract origin or specification out of range", 0);
    return NULL;
  }

  offset -= u->unit_data_offset;

  unit_buf =
      make_dwarf_buf(".debug_info", ddata->dwarf_sections.data[DEBUG_INFO],
                     u->unit_data + offset, u->unit_data_len - offset,
                     ddata->is_bigendian, error_callback, data);

  code = read_uleb128(&unit_buf);
  if (code == 0) {
    dwarf_buf_error(&unit_buf, "invalid abstract origin or specification", 0);
    return NULL;
  }

  abbrev = lookup_abbrev(&u->abbrevs, code, error_callback, data);
  if (abbrev == NULL) {
    return NULL;
  }

  // The attributes can be in any order, so read them all.
  ret = NULL;
  have_linkage_name = 0;
  have_decl_lineno = 0;
  for (i = 0; i < abbrev->num_attrs; ++i) {
    struct attr_val val;

    if (!read_attribute(abbrev->attrs[i].form, (uint64_t)abbrev->attrs[i].val,
                        &unit_buf, u->is_dwarf64, u->version, u->addrsize,
                        &ddata->dwarf_sections, ddata->altlink, &val)) {
      return NULL;
    }

    switch (abbrev->attrs[i].name) {
      case DW_AT_name:
        // Third name preference: don't override.  A name we found in some
        // other way, will normally be more useful -- e.g., this name is
        // normally not mangled.
        if (ret != NULL) {
          break;
        }
        if (!resolve_string(&ddata->dwarf_sections, u->is_dwarf64,
                            ddata->is_bigendian, u->str_offsets_base, &val,
                            error_callback, data, &ret)) {
          return NULL;
        }
        break;

      case DW_AT_linkage_name:
      case DW_AT_MIPS_linkage_name:
        // First name preference: override all.
        {
          const char *s;

          s = NULL;
          if (!resolve_string(&ddata->dwarf_sections, u->is_dwarf64,
                              ddata->is_bigendian, u->str_offsets_base, &val,
                              error_callback, data, &s)) {
            return NULL;
          }
          if (s != NULL) {
            ret = s;
            have_linkage_name = 1;
          }
        }
        break;

      case DW_AT_abstract_origin:
      case DW_AT_specification:
        // Second name preference: override DW_AT_name, don't override
        // DW_AT_linkage_name.  The referenced DIE can refer to another
        // one: with -flto GCC emits a concrete instance in the unit it
        // writes at link time whose abstract origin, in the unit written
        // at compile time, has an abstract origin itself.
        if (!have_linkage_name || !have_decl_lineno) {
          const char *name;
          int lineno;

          lineno = 0;
          name = read_referenced_name_from_attr(ddata, u, &abbrev->attrs[i],
                                                &val, error_callback, data,
                                                &lineno, references_left);
          if (name != NULL && !have_linkage_name) {
            ret = name;
          }
          // The line of this DIE goes first.
          if (lineno != 0 && !have_decl_lineno) {
            *decl_lineno = lineno;
          }
        }
        break;

      case DW_AT_decl_line:
        if (val.encoding == ATTR_VAL_UINT) {
          *decl_lineno = (int)val.u.uint;
          have_decl_lineno = 1;
        }
        break;

      default:
        break;
    }
  }

  return ret;
}

// Add a range to a unit that maps to a function.  This is called via
// add_ranges.  Returns 1 on success, 0 on error.

static int add_function_range(struct stacktrail_state *state, void *rdata,
                              uintptr_t lowpc, uintptr_t highpc,
                              stacktrail_error_callback error_callback,
                              void *data, void *pvec) {
  struct function *function = (struct function *)rdata;
  struct function_vector *vec = (struct function_vector *)pvec;
  struct function_addrs *p;

  // Skip a range that covers no address.  GCC emits one for an inlined
  // function that was optimized away entirely.  Such a range never
  // matches a PC, but when it lies inside the range of another inlined
  // function it is the last range that starts at or before every PC
  // that follows it, and the searches in report_inlined_functions and
  // dwarf_lookup_pc stop there: they only go back to earlier ranges
  // that start at the same address.
  if (lowpc >= highpc) {
    return 1;
  }

  if (vec->count > 0) {
    p = (struct function_addrs *)vec->vec.base + (vec->count - 1);
    if (lowpc == p->high && function == p->function) {
      if (highpc > p->high) {
        p->high = highpc;
      }
      return 1;
    }
  }

  p = ((struct function_addrs *)stacktrail_vector_grow(
      state, &vec->vec, sizeof(struct function_addrs), error_callback, data));
  if (p == NULL) {
    return 0;
  }

  p->low = lowpc;
  p->high = highpc;
  p->function = function;

  ++vec->count;

  return 1;
}

// A function whose children are being read.

struct function_scope {
  // The function around this one, or the next unused structure.
  struct function_scope *next;
  // The function, which gets the functions inlined into it.
  struct function *function;
  // The addresses of these functions.
  struct function_vector inlined;
  // How many entries with children are open around the function.
  size_t depth;
};

// The functions whose children are being read.  This is a list and not a
// recursion because the stack can be small.

struct function_scopes {
  // The innermost function, or NULL.
  struct function_scope *innermost;
  // How many functions are in this list.
  int count;
  // Structures to use again.
  struct function_scope *unused;
  // All functions that have been read, to release them after an error.
  struct function *functions;
};

// Begin to read the children of FUNCTION at DEPTH.  Returns 1 on success, 0 on
// error.

static int open_function_scope(struct stacktrail_state *state,
                               struct function_scopes *scopes,
                               struct function *function, size_t depth,
                               stacktrail_error_callback error_callback,
                               void *data) {
  struct function_scope *scope;

  scope = scopes->unused;
  if (scope != NULL) {
    scopes->unused = scope->next;
  } else {
    scope = ((struct function_scope *)stacktrail_alloc(state, sizeof *scope,
                                                       error_callback, data));
    if (scope == NULL) {
      return 0;
    }
  }
  memset(scope, 0, sizeof *scope);
  scope->function = function;
  scope->depth = depth;
  scope->next = scopes->innermost;
  scopes->innermost = scope;
  ++scopes->count;
  return 1;
}

// All children of the innermost function are read: give it the functions
// inlined into it.  Returns 1 on success, 0 on error.

static int close_function_scope(struct stacktrail_state *state,
                                struct function_scopes *scopes,
                                stacktrail_error_callback error_callback,
                                void *data) {
  struct function_scope *scope;
  struct function_vector *fvec;
  struct function_addrs *p;
  struct function_addrs *faddrs;

  scope = scopes->innermost;
  fvec = &scope->inlined;
  if (fvec->count > 0) {
    // Allocate a trailing entry, but don't include it in fvec->count.
    p = ((struct function_addrs *)stacktrail_vector_grow(
        state, &fvec->vec, sizeof(struct function_addrs), error_callback,
        data));
    if (p == NULL) {
      return 0;
    }
    p->low = UINTPTR_MAX;
    p->high = p->low;
    p->function = NULL;

    if (!stacktrail_vector_release(state, &fvec->vec, error_callback, data)) {
      return 0;
    }

    faddrs = (struct function_addrs *)fvec->vec.base;
    stacktrail_qsort(faddrs, fvec->count, sizeof(struct function_addrs),
                     function_addrs_compare);

    scope->function->function_addrs = faddrs;
    scope->function->function_addrs_count = fvec->count;
  }

  scopes->innermost = scope->next;
  --scopes->count;
  scope->next = scopes->unused;
  scopes->unused = scope;
  return 1;
}

// Release SCOPES, also after an error.

static void free_function_scopes(struct stacktrail_state *state,
                                 struct function_scopes *scopes,
                                 stacktrail_error_callback error_callback,
                                 void *data) {
  struct function_scope *scope;

  while (scopes->innermost != NULL) {
    scope = scopes->innermost;
    scopes->innermost = scope->next;
    stacktrail_vector_free(state, &scope->inlined.vec, error_callback, data);
    stacktrail_free(state, scope, sizeof *scope, error_callback, data);
  }
  while (scopes->unused != NULL) {
    scope = scopes->unused;
    scopes->unused = scope->next;
    stacktrail_free(state, scope, sizeof *scope, error_callback, data);
  }
}

// Release all functions in SCOPES with the addresses of the functions inlined
// into them, after an error.

static void free_functions(struct stacktrail_state *state,
                           struct function_scopes *scopes,
                           stacktrail_error_callback error_callback,
                           void *data) {
  while (scopes->functions != NULL) {
    struct function *function = scopes->functions;

    scopes->functions = function->previous;
    if (function->function_addrs != NULL) {
      // There is an extra entry at the end.
      stacktrail_free(
          state, function->function_addrs,
          (function->function_addrs_count + 1) * sizeof(struct function_addrs),
          error_callback, data);
    }
    stacktrail_free(state, function, sizeof *function, error_callback, data);
  }
}

// Read entries and all their children up to the end of the unit, or to the end
// of the entries that UNIT_BUF is in.  Add function addresses to VEC_FUNCTION,
// or for inlined functions to the function around them in SCOPES.  Returns 1 on
// success, 0 on error.

static int read_function_entries(
    struct stacktrail_state *state, struct dwarf_data *ddata, struct unit *u,
    struct dwarf_buf *unit_buf, const struct line_header *lhdr,
    stacktrail_error_callback error_callback, void *data,
    struct function_vector *vec_function, struct function_scopes *scopes) {
  // How many entries with children are open.
  size_t depth;

  depth = 0;
  while (unit_buf->left > 0) {
    uint64_t code;
    const struct abbrev *abbrev;
    int is_function;
    struct function *function;
    struct function_vector *vec;
    size_t i;
    struct pcrange pcrange;
    int have_linkage_name;
    int have_decl_lineno;

    code = read_uleb128(unit_buf);
    if (code == 0) {
      if (depth == 0) {
        return 1;
      }
      --depth;
      if (scopes->innermost != NULL && scopes->innermost->depth == depth &&
          !close_function_scope(state, scopes, error_callback, data)) {
        return 0;
      }
      continue;
    }

    abbrev = lookup_abbrev(&u->abbrevs, code, error_callback, data);
    if (abbrev == NULL) {
      return 0;
    }

    is_function = (abbrev->tag == DW_TAG_subprogram ||
                   abbrev->tag == DW_TAG_entry_point ||
                   abbrev->tag == DW_TAG_inlined_subroutine);

    if (abbrev->tag == DW_TAG_inlined_subroutine && scopes->innermost != NULL) {
      vec = &scopes->innermost->inlined;
    } else {
      vec = vec_function;
    }

    function = NULL;
    if (is_function) {
      function = ((struct function *)stacktrail_alloc(state, sizeof *function,
                                                      error_callback, data));
      if (function == NULL) {
        return 0;
      }
      memset(function, 0, sizeof *function);
      function->previous = scopes->functions;
      scopes->functions = function;
    }

    memset(&pcrange, 0, sizeof pcrange);
    have_linkage_name = 0;
    have_decl_lineno = 0;
    for (i = 0; i < abbrev->num_attrs; ++i) {
      struct attr_val val;

      if (!read_attribute(abbrev->attrs[i].form, (uint64_t)abbrev->attrs[i].val,
                          unit_buf, u->is_dwarf64, u->version, u->addrsize,
                          &ddata->dwarf_sections, ddata->altlink, &val)) {
        return 0;
      }

      if (is_function) {
        switch (abbrev->attrs[i].name) {
          case DW_AT_call_file:
            if (val.encoding == ATTR_VAL_UINT) {
              if (val.u.uint >= lhdr->filenames_count) {
                dwarf_buf_error(unit_buf,
                                ("invalid file number in "
                                 "DW_AT_call_file attribute"),
                                0);
                return 0;
              }
              function->caller_filename = lhdr->filenames[val.u.uint].name;
            }
            break;

          case DW_AT_GNU_discriminator:
            if (val.encoding == ATTR_VAL_UINT) {
              function->caller_disc = (unsigned int)val.u.uint;
            }
            break;

          case DW_AT_decl_line:
            if (val.encoding == ATTR_VAL_UINT) {
              function->decl_lineno = (int)val.u.uint;
              have_decl_lineno = 1;
            }
            break;

          case DW_AT_call_line:
            if (val.encoding == ATTR_VAL_UINT) {
              function->caller_lineno = (int)val.u.uint;
            }
            break;

          case DW_AT_abstract_origin:
          case DW_AT_specification:
            // Second name preference: override DW_AT_name, don't override
            // DW_AT_linkage_name.
            if (!have_linkage_name || !have_decl_lineno) {
              const char *name;
              int references_left;
              int lineno;

              references_left = DWARF_MAX_REFERENCES;
              lineno = 0;
              name = read_referenced_name_from_attr(ddata, u, &abbrev->attrs[i],
                                                    &val, error_callback, data,
                                                    &lineno, &references_left);
              if (name != NULL && !have_linkage_name) {
                function->name = name;
              }
              if (lineno != 0 && !have_decl_lineno) {
                function->decl_lineno = lineno;
              }
            }
            break;

          case DW_AT_name:
            // Third name preference: don't override.
            if (function->name != NULL) {
              break;
            }
            if (!resolve_string(&ddata->dwarf_sections, u->is_dwarf64,
                                ddata->is_bigendian, u->str_offsets_base, &val,
                                error_callback, data, &function->name)) {
              return 0;
            }
            break;

          case DW_AT_linkage_name:
          case DW_AT_MIPS_linkage_name:
            // First name preference: override all.
            {
              const char *s;

              s = NULL;
              if (!resolve_string(&ddata->dwarf_sections, u->is_dwarf64,
                                  ddata->is_bigendian, u->str_offsets_base,
                                  &val, error_callback, data, &s)) {
                return 0;
              }
              if (s != NULL) {
                function->name = s;
                have_linkage_name = 1;
              }
            }
            break;

          case DW_AT_low_pc:
          case DW_AT_high_pc:
          case DW_AT_ranges:
            update_pcrange(&abbrev->attrs[i], &val, &pcrange);
            break;

          default:
            break;
        }
      }
    }

    // If we couldn't find a name for the function, we have no use
    // for it.
    if (is_function && function->name == NULL) {
      scopes->functions = function->previous;
      stacktrail_free(state, function, sizeof *function, error_callback, data);
      is_function = 0;
    }

    if (is_function) {
      if (pcrange.have_ranges || (pcrange.have_lowpc && pcrange.have_highpc)) {
        if (!add_ranges(state, &ddata->dwarf_sections, ddata->base_address,
                        ddata->is_bigendian, u, &pcrange, add_function_range,
                        (void *)function, error_callback, data, (void *)vec)) {
          return 0;
        }
      } else {
        scopes->functions = function->previous;
        stacktrail_free(state, function, sizeof *function, error_callback,
                        data);
        is_function = 0;
      }
    }

    if (abbrev->has_children) {
      if (is_function) {
        if (scopes->count >= DWARF_MAX_DEPTH) {
          dwarf_buf_error(unit_buf, "DWARF functions nested too deeply", 0);
          return 0;
        }
        if (!open_function_scope(state, scopes, function, depth, error_callback,
                                 data)) {
          return 0;
        }
      }
      ++depth;
    }
  }

  // The data can end inside of a function.
  while (scopes->innermost != NULL) {
    if (!close_function_scope(state, scopes, error_callback, data)) {
      return 0;
    }
  }

  return 1;
}

// Read function name information for a compilation unit.  We look
// through the whole unit looking for function tags.  Returns 1 on success, 0
// if there was an error, so that there are no functions.

static int read_function_info(
    struct stacktrail_state *state, struct dwarf_data *ddata,
    const struct line_header *lhdr, stacktrail_error_callback error_callback,
    void *data, struct unit *u, struct function_vector *fvec,
    struct function_addrs **ret_addrs, size_t *ret_addrs_count) {
  struct function_vector lvec;
  struct function_vector *pfvec;
  struct dwarf_buf unit_buf;
  struct function_scopes scopes;
  struct function_addrs *p;
  struct function_addrs *addrs;
  size_t addrs_count;

  // Use FVEC if it is not NULL.  Otherwise use our own vector.
  if (fvec != NULL) {
    pfvec = fvec;
  } else {
    memset(&lvec, 0, sizeof lvec);
    pfvec = &lvec;
  }

  unit_buf = make_dwarf_buf(
      ".debug_info", ddata->dwarf_sections.data[DEBUG_INFO], u->unit_data,
      u->unit_data_len, ddata->is_bigendian, error_callback, data);

  memset(&scopes, 0, sizeof scopes);
  while (unit_buf.left > 0) {
    int ret;

    ret = read_function_entries(state, ddata, u, &unit_buf, lhdr,
                                error_callback, data, pfvec, &scopes);
    free_function_scopes(state, &scopes, error_callback, data);
    if (!ret) {
      goto fail;
    }
  }

  if (pfvec->count == 0) {
    return 1;
  }

  // Allocate a trailing entry, but don't include it in
  // pfvec->count.
  p = ((struct function_addrs *)stacktrail_vector_grow(
      state, &pfvec->vec, sizeof(struct function_addrs), error_callback, data));
  if (p == NULL) {
    goto fail;
  }
  p->low = UINTPTR_MAX;
  p->high = p->low;
  p->function = NULL;

  addrs_count = pfvec->count;

  if (fvec == NULL) {
    if (!stacktrail_vector_release(state, &lvec.vec, error_callback, data)) {
      goto fail;
    }
    addrs = (struct function_addrs *)pfvec->vec.base;
  } else {
    // Finish this list of addresses, but leave the remaining space in
    // the vector available for the next function unit.
    addrs = ((struct function_addrs *)stacktrail_vector_finish(
        state, &fvec->vec, error_callback, data));
    if (addrs == NULL) {
      goto fail;
    }
    fvec->count = 0;
  }

  stacktrail_qsort(addrs, addrs_count, sizeof(struct function_addrs),
                   function_addrs_compare);

  *ret_addrs = addrs;
  *ret_addrs_count = addrs_count;
  return 1;

fail:
  free_functions(state, &scopes, error_callback, data);
  // FVEC must not take the functions along to the next unit.
  if (fvec == NULL) {
    stacktrail_vector_free(state, &lvec.vec, error_callback, data);
  } else {
    fvec->vec.alc += fvec->vec.size;
    fvec->vec.size = 0;
    fvec->count = 0;
  }
  return 0;
}

// Return the innermost of the COUNT ranges in ADDRS that includes PC, or NULL.
// They are sorted, and an extra entry follows them.

static const struct function_addrs *find_function_addrs(
    uintptr_t pc, const struct function_addrs *addrs, size_t count) {
  struct function_addrs *p;

  // Our search isn't safe if pc == -1, as that is the sentinel
  // value.
  if (count == 0 || pc + 1 == 0) {
    return NULL;
  }

  p = ((struct function_addrs *)bsearch(
      &pc, addrs, count, sizeof(struct function_addrs), function_addrs_search));
  if (p == NULL) {
    return NULL;
  }

  // Here pc >= p->low && pc <= (p + 1)->low.  The function_addrs are
  // sorted by low, so if pc > p->low we are at the end of a range of
  // function_addrs with the same low value.  If pc == p->low walk
  // forward to the end of the range with that low value.  Then walk
  // backward and use the first range that includes pc.
  while (pc == (p + 1)->low) {
    ++p;
  }
  while (pc >= p->high) {
    if (p == addrs || (p - 1)->low < p->low) {
      return NULL;
    }
    --p;
  }
  return p;
}

// Return the function inlined into FUNCTION at PC, or NULL.

static struct function *find_inlined_function(uintptr_t pc,
                                              const struct function *function) {
  const struct function_addrs *p = find_function_addrs(
      pc, function->function_addrs, function->function_addrs_count);

  return p == NULL ? NULL : p->function;
}

// See if PC is inlined in FUNCTION.  If it is, pass the inlined
// information to CALLBACK, and update FILENAME, LINENO and DISC for the caller.
// Returns whatever CALLBACK returns, or 0 to keep going.

static int report_inlined_functions(const struct stacktrail_state *state,
                                    uintptr_t pc, struct function *function,
                                    stacktrail_full_callback callback,
                                    void *data, const char **filename,
                                    int *lineno, unsigned int *disc) {
  struct function *inlined[DWARF_INLINED_PER_CALL];
  int count;
  int ret;

  // The innermost function is reported first, so collect them.
  count = 0;
  while (count < DWARF_INLINED_PER_CALL) {
    function = find_inlined_function(pc, function);
    if (function == NULL) {
      break;
    }
    inlined[count] = function;
    ++count;
  }

  // Report any calls inlined into the last one.
  if (count == DWARF_INLINED_PER_CALL) {
    ret = report_inlined_functions(state, pc, inlined[count - 1], callback,
                                   data, filename, lineno, disc);
    if (ret != 0) {
      return ret;
    }
  }

  while (count > 0) {
    --count;

    // Report this inlined call.
    ret = stacktrail_report_frame(state, callback, data, pc, *filename, *lineno,
                                  inlined[count]->name, *disc,
                                  inlined[count]->decl_lineno);
    if (ret != 0) {
      return ret;
    }

    // Our caller will report the caller of the inlined function; tell
    // it the appropriate filename, line number, and discriminator.
    *filename = inlined[count]->caller_filename;
    *lineno = inlined[count]->caller_lineno;
    *disc = inlined[count]->caller_disc;
  }

  return 0;
}

// Return the lines and functions of U, or NULL if they have not been read.

static const struct unit_code *load_unit_code(
    const struct stacktrail_state *state, struct unit *u) {
  if (!state->threaded) {
    return u->code;
  }
  return stacktrail_atomic_load_pointer(&u->code);
}

// The error callback for one unit and its argument, and whether memory ran out.

struct unit_errors {
  stacktrail_error_callback error_callback;
  void *data;
  int is_out_of_memory;
};

static void unit_error(void *data, const char *msg, int errnum) {
  struct unit_errors *errors = (struct unit_errors *)data;

  if (errnum == ENOMEM) {
    errors->is_out_of_memory = 1;
  }
  errors->error_callback(errors->data, msg, errnum);
}

// Read the lines and functions of U.  OLD is what an earlier call has read when
// the memory was not enough for the functions, or NULL.  Returns
// &unusable_unit_code if there are no lines or they cannot be read.  If only
// the functions cannot be read, returns the lines alone.  Returns OLD, or NULL,
// if memory ran out and nothing more was read than before.

static const struct unit_code *read_unit_code(
    struct stacktrail_state *state, struct dwarf_data *ddata, struct unit *u,
    const struct unit_code *old, stacktrail_error_callback error_callback,
    void *data) {
  struct unit_errors errors = {error_callback, data, 0};
  struct unit_code *code;
  struct line_header lhdr;

  code = ((struct unit_code *)stacktrail_alloc(state, sizeof *code, unit_error,
                                               &errors));
  if (code == NULL) {
    return old;
  }
  memset(code, 0, sizeof *code);
  if (!read_line_info(state, ddata, unit_error, &errors, u, &lhdr, &code->lines,
                      &code->lines_count)) {
    stacktrail_free(state, code, sizeof *code, error_callback, data);
    return errors.is_out_of_memory ? old : &unusable_unit_code;
  }

  // If not threaded, reuse DDATA->FVEC for better memory consumption.
  if (!read_function_info(state, ddata, &lhdr, unit_error, &errors, u,
                          state->threaded ? NULL : &ddata->fvec,
                          &code->function_addrs, &code->function_addrs_count)) {
    code->is_incomplete = errors.is_out_of_memory;
    if (code->is_incomplete && old != NULL) {
      // The same lines again, which nobody has seen yet.
      free_line_names(state, lhdr.filenames, lhdr.filenames_count,
                      error_callback, data);
      stacktrail_free(state, code->lines,
                      (code->lines_count + 1) * sizeof *code->lines,
                      error_callback, data);
      stacktrail_free(state, code, sizeof *code, error_callback, data);
      code = NULL;
    }
  }
  free_line_header(state, &lhdr, error_callback, data);
  return code != NULL ? code : old;
}

// Return the lines and functions of U, and read them if that was not done yet
// or if memory ran out the last time.  Returns &unusable_unit_code if there are
// no lines or they cannot be read, and NULL if there is not enough memory now.

static const struct unit_code *get_unit_code(
    struct stacktrail_state *state, struct dwarf_data *ddata, struct unit *u,
    stacktrail_error_callback error_callback, void *data) {
  const struct unit_code *old = load_unit_code(state, u);
  const struct unit_code *code;

  if (old != NULL && !old->is_incomplete) {
    return old;
  }
  code = read_unit_code(state, ddata, u, old, error_callback, data);
  if (code == old) {
    return old;
  }

  // When running in threaded mode, another thread can do the same
  // simultaneously.  It presumably read the same information; we just leak one
  // of the two.  But if something failed here, keep what the other one has
  // read.
  if (!state->threaded) {
    u->code = code;
  } else if (code != &unusable_unit_code && !code->is_incomplete) {
    stacktrail_atomic_store_pointer(&u->code, code);
  } else if (!stacktrail_sync_bool_compare_and_swap(&u->code, old, code)) {
    code = load_unit_code(state, u);
  }
  return code;
}

// Data passed to dwarf_symname_callback.

struct dwarf_symname {
  // See stacktrail_init_own_data.
  struct stacktrail_moredata own;
  // The symbol name, or NULL.
  const char *name;
};

// Record the symbol name for dwarf_symname.

static void dwarf_symname_callback(void *vdata, uintptr_t pc ATTRIBUTE_UNUSED,
                                   const char *symname,
                                   uintptr_t symval ATTRIBUTE_UNUSED,
                                   uintptr_t symsize ATTRIBUTE_UNUSED) {
  struct dwarf_symname *symdata =
      (struct dwarf_symname *)stacktrail_own_data(vdata);

  symdata->name = symname;
}

// Return the name of the symbol at PC from the symbol table, or NULL.  Errors
// are ignored, such as a missing symbol table.

static const char *dwarf_symname(struct stacktrail_state *state, uintptr_t pc) {
  syminfo syminfo_fn;
  struct dwarf_symname symdata;

  syminfo_fn = stacktrail_load_syminfo_fn(state);
  if (syminfo_fn == NULL) {
    return NULL;
  }

  stacktrail_init_own_data(&symdata.own);
  symdata.name = NULL;
  (void)syminfo_fn(state, pc, dwarf_symname_callback, stacktrail_ignore_error,
                   &symdata);
  return symdata.name;
}

// Set *FILENAME to the absolute name of U, or to NULL if U has no name. Returns
// 1 on success, 0 on an allocation failure.

static int unit_abs_filename(struct stacktrail_state *state, struct unit *u,
                             const char **filename,
                             stacktrail_error_callback error_callback,
                             void *data) {
  const char *name;

  if (!state->threaded) {
    name = u->abs_filename;
  } else {
    name = stacktrail_atomic_load_pointer(&u->abs_filename);
  }
  if (name == NULL) {
    name = u->filename;
    if (name != NULL && !IS_ABSOLUTE_PATH(name) && u->comp_dir != NULL) {
      name = join_path(state, u->comp_dir, name, error_callback, data);
      if (name == NULL) {
        return 0;
      }
    }
    // If another thread does the same, we leak one of the two names.
    if (!state->threaded) {
      u->abs_filename = name;
    } else {
      stacktrail_atomic_store_pointer(&u->abs_filename, name);
    }
  }
  *filename = name;
  return 1;
}

// Look for a PC in the DWARF mapping for one module.  On success,
// call CALLBACK and return whatever it returns.  On error, call
// ERROR_CALLBACK and return 0.  Sets *FOUND to 1 if the PC is found,
// 0 if not.  Where the debug info of a unit lacks the function, its name
// comes from the symbol table.

static int dwarf_lookup_pc(struct stacktrail_state *state,
                           struct dwarf_data *ddata, uintptr_t pc,
                           stacktrail_full_callback callback,
                           stacktrail_error_callback error_callback, void *data,
                           int *found) {
  struct unit_addrs *entry;
  int found_entry;
  struct unit *u;
  const struct unit_code *code;
  struct line *ln;
  const struct function_addrs *fmatch;
  struct function *function;
  const char *filename;
  int lineno;
  unsigned int disc;
  int ret;

  *found = 1;

  // Find an address range that includes PC.  Our search isn't safe if
  // PC == -1, as we use that as a sentinel value, so skip the search
  // in that case.
  entry = (ddata->addrs_count == 0 || pc + 1 == 0
               ? NULL
               : bsearch(&pc, ddata->addrs, ddata->addrs_count,
                         sizeof(struct unit_addrs), unit_addrs_search));

  if (entry == NULL) {
    *found = 0;
    return 0;
  }

  // Here pc >= entry->low && pc <= (entry + 1)->low.  The unit_addrs
  // are sorted by low, so if pc > entry->low we are at the end of a range
  // of unit_addrs with the same low value.  If pc == entry->low walk
  // forward to the end of the range with that low value.  Then walk
  // backward and use the first range that includes pc.
  while (pc == (entry + 1)->low) {
    ++entry;
  }
  found_entry = 0;
  while (1) {
    if (pc < entry->high) {
      found_entry = 1;
      break;
    }
    if (entry == ddata->addrs) {
      break;
    }
    if ((entry - 1)->low < entry->low) {
      break;
    }
    --entry;
  }
  if (!found_entry) {
    *found = 0;
    return 0;
  }

  // Skip units with no useful line number information by walking
  // backward, to see if there is a better compilation unit for this PC.
  while (1) {
    u = entry->u;
    code = get_unit_code(state, ddata, u, error_callback, data);
    if ((code != NULL && code != &unusable_unit_code) ||
        entry == ddata->addrs || pc < (entry - 1)->low ||
        pc >= (entry - 1)->high) {
      break;
    }
    --entry;
  }

  if (code == NULL || code == &unusable_unit_code) {
    return stacktrail_report_frame(state, callback, data, pc, NULL, 0,
                                   dwarf_symname(state, pc), 0, 0);
  }

  // Search for PC within this unit.

  ln = (struct line *)bsearch(&pc, code->lines, code->lines_count,
                              sizeof(struct line), line_search);
  if (ln == NULL) {
    // The PC is between the low_pc and high_pc attributes of the
    // compilation unit, but no entry in the line table covers it.
    // This implies that the start of the compilation unit has no
    // line number information.

    if (!unit_abs_filename(state, u, &filename, error_callback, data)) {
      *found = 0;
      return 0;
    }

    return stacktrail_report_frame(state, callback, data, pc, filename, 0,
                                   dwarf_symname(state, pc), 0, 0);
  }

  if (ln->idx >= 0) {
    filename = ln->filename;
    lineno = ln->lineno;
    disc = (unsigned int)ln->disc;
  } else {
    // The PC is behind the end of a sequence, and no other one covers it.
    if (!unit_abs_filename(state, u, &filename, error_callback, data)) {
      *found = 0;
      return 0;
    }
    lineno = 0;
    disc = 0;
  }

  // Search for function name within this unit.

  fmatch =
      find_function_addrs(pc, code->function_addrs, code->function_addrs_count);
  if (fmatch == NULL) {
    return stacktrail_report_frame(state, callback, data, pc, filename, lineno,
                                   dwarf_symname(state, pc), disc, 0);
  }

  function = fmatch->function;

  ret = report_inlined_functions(state, pc, function, callback, data, &filename,
                                 &lineno, &disc);
  if (ret != 0) {
    return ret;
  }

  return stacktrail_report_frame(
      state, callback, data, pc, filename, lineno,
      function->name != NULL ? function->name : dwarf_symname(state, pc), disc,
      function->decl_lineno);
}

// Return the file/line information for a PC using the DWARF mapping
// we built earlier.

int stacktrail_dwarf_fileline(struct stacktrail_state *state, uintptr_t pc,
                              stacktrail_full_callback callback,
                              stacktrail_error_callback error_callback,
                              void *data) {
  struct stacktrail_list_entry *entry;
  int found;
  int ret;

  for (entry = stacktrail_list_load(state, &state->fileline_data);
       entry != NULL; entry = stacktrail_list_load(state, &entry->next)) {
    struct dwarf_data *const ddata = (struct dwarf_data *)entry;

    if (stacktrail_is_unloaded(ddata->base_address.unloaded)) {
      continue;
    }
    ret = dwarf_lookup_pc(state, ddata, pc, callback, error_callback, data,
                          &found);
    if (ret != 0 || found) {
      return ret;
    }
  }

  // The module that contains PC may have no debug info, while another one
  // does.  We can still get the function name from the symbol table.

  return stacktrail_report_frame(state, callback, data, pc, NULL, 0,
                                 dwarf_symname(state, pc), 0, 0);
}

// Initialize our data structures from the DWARF debug info for a
// file.  Return NULL on failure.

static struct dwarf_data *build_dwarf_data(
    struct stacktrail_state *state, struct stacktrail_base_address base_address,
    const struct dwarf_sections *dwarf_sections, int is_bigendian,
    struct dwarf_data *altlink, stacktrail_error_callback error_callback,
    void *data) {
  struct unit_addrs_vector addrs_vec;
  struct unit_vector units_vec;
  struct dwarf_data *fdata;

  fdata = ((struct dwarf_data *)stacktrail_alloc(
      state, sizeof(struct dwarf_data), error_callback, data));
  if (fdata == NULL) {
    return NULL;
  }

  if (!build_address_map(state, base_address, dwarf_sections, is_bigendian,
                         altlink, error_callback, data, &addrs_vec,
                         &units_vec)) {
    stacktrail_free(state, fdata, sizeof *fdata, error_callback, data);
    return NULL;
  }

  fdata->altlink = altlink;
  fdata->base_address = base_address;
  fdata->addrs = (struct unit_addrs *)addrs_vec.vec.base;
  fdata->addrs_count = addrs_vec.count;
  fdata->units = (struct unit **)units_vec.vec.base;
  fdata->units_count = units_vec.count;
  fdata->dwarf_sections = *dwarf_sections;
  fdata->is_bigendian = is_bigendian;
  memset(&fdata->fvec, 0, sizeof fdata->fvec);

  return fdata;
}

// Leave out what follows the last zero byte of the string section INDEX.
// Every string that starts inside the section then ends inside it.

static void end_strings_in_section(struct dwarf_sections *sections, int index) {
  while (sections->size[index] > 0 &&
         sections->data[index][sections->size[index] - 1] != 0) {
    --sections->size[index];
  }
}

// Build our data structures from the DWARF sections for a module, and append
// them to the list STATE->FILELINE_DATA.

int stacktrail_dwarf_add(struct stacktrail_state *state,
                         struct stacktrail_base_address base_address,
                         const struct dwarf_sections *dwarf_sections,
                         int is_bigendian, struct dwarf_data *fileline_altlink,
                         stacktrail_error_callback error_callback, void *data,
                         fileline *fileline_fn,
                         struct dwarf_data **fileline_entry) {
  struct dwarf_data *fdata;
  struct dwarf_sections sections;

  sections = *dwarf_sections;
  end_strings_in_section(&sections, DEBUG_STR);
  end_strings_in_section(&sections, DEBUG_LINE_STR);

  fdata = build_dwarf_data(state, base_address, &sections, is_bigendian,
                           fileline_altlink, error_callback, data);
  if (fdata == NULL) {
    return 0;
  }

  if (fileline_entry != NULL) {
    *fileline_entry = fdata;
  }

  stacktrail_list_append(state, &state->fileline_data, &fdata->link);

  *fileline_fn = stacktrail_dwarf_fileline;

  return 1;
}
