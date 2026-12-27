// SPDX-FileCopyrightText: 2015-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Tristan Gingold, AdaCore
//
// SPDX-License-Identifier: BSD-3-Clause

// Get debug data from a PE/COFF file for backtraces. Adapted from elf.c by
// Tristan Gingold, AdaCore.

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/private/platform_config.h>
#include <libstacktrail/stacktrail.h>

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <wchar.h>

#ifdef HAVE_WINDOWS_H
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif

#  ifndef NOMINMAX
#    define NOMINMAX
#  endif

#  include <windows.h>

#  ifdef HAVE_PSAPI_H
// The functions of kernel32.dll, without another library.
#    define PSAPI_VERSION 2
#    include <psapi.h>
#  endif

#  if LIBSTACKTRAIL_IS(CPU_ARM)
#    define NTAPI
#  else
#    define NTAPI __stdcall
#  endif

// This is a simplified (but binary compatible) version of what Microsoft
// defines in their documentation.
struct dll_notification_data {
  ULONG reserved;
  // The name as UNICODE_STRING struct.
  PVOID full_dll_name;
  PVOID base_dll_name;
  PVOID dll_base;
  ULONG size_of_image;
};

#  define LDR_DLL_NOTIFICATION_REASON_LOADED 1

typedef LONG NTSTATUS;
typedef VOID(CALLBACK *LDR_DLL_NOTIFICATION)(
    ULONG, const struct dll_notification_data *, PVOID);
typedef NTSTATUS(NTAPI *LDR_REGISTER_FUNCTION)(ULONG, LDR_DLL_NOTIFICATION,
                                               PVOID, PVOID *);
typedef NTSTATUS(NTAPI *LDR_UNREGISTER_FUNCTION)(PVOID);
typedef BOOLEAN(NTAPI *RTL_SHUTDOWN_FUNCTION)(void);
#endif

// Coff file header.

typedef struct {
  uint16_t machine;
  uint16_t number_of_sections;
  uint32_t time_date_stamp;
  uint32_t pointer_to_symbol_table;
  uint32_t number_of_symbols;
  uint16_t size_of_optional_header;
  uint16_t characteristics;
} b_coff_file_header;

// Coff optional header.

typedef struct {
  uint16_t magic;
  uint8_t major_linker_version;
  uint8_t minor_linker_version;
  uint32_t size_of_code;
  uint32_t size_of_initialized_data;
  uint32_t size_of_uninitialized_data;
  uint32_t address_of_entry_point;
  uint32_t base_of_code;
  union {
    struct {
      uint32_t base_of_data;
      uint32_t image_base;
    } pe;
    struct {
      uint64_t image_base;
    } pep;
  } u;
} __attribute__((packed)) b_coff_optional_header;

// Values of magic in optional header.

#define PE_MAGIC 0x10b   // PE32 executable.
#define PEP_MAGIC 0x20b  // PE32+ executable (for 64bit targets).

// Coff section header.

typedef struct {
  char name[8];
  uint32_t virtual_size;
  uint32_t virtual_address;
  uint32_t size_of_raw_data;
  uint32_t pointer_to_raw_data;
  uint32_t pointer_to_relocations;
  uint32_t pointer_to_line_numbers;
  uint16_t number_of_relocations;
  uint16_t number_of_line_numbers;
  uint32_t characteristics;
} __attribute__((packed)) b_coff_section_header;

// Coff symbol name.

typedef union {
  char short_name[8];
  struct {
    unsigned char zeroes[4];
    unsigned char off[4];
  } long_name;
} b_coff_name;

// Coff symbol (external representation which is unaligned).

typedef struct {
  b_coff_name name;
  unsigned char value[4];
  unsigned char section_number[2];
  unsigned char type[2];
  unsigned char storage_class;
  unsigned char number_of_aux_symbols;
} b_coff_external_symbol;

// Symbol types.

#define N_TBSHFT 4                  // Shift for the derived type.
#define IMAGE_SYM_DTYPE_FUNCTION 2  // Function derived type.

// Size of a coff symbol.

#define SYM_SZ 18

// Coff symbol, internal representation (aligned).

typedef struct {
  const char *name;
  uint32_t value;
  int16_t sec;
  uint16_t type;
  uint16_t sc;
} b_coff_internal_symbol;

// Names of sections, indexed by enum dwarf_section in internal.h.

static const char *const debug_section_names[DEBUG_MAX] = {
    ".debug_info",        ".debug_line",     ".debug_abbrev",
    ".debug_ranges",      ".debug_str",      ".debug_addr",
    ".debug_str_offsets", ".debug_line_str", ".debug_rnglists"};

// Information we gather for the sections we care about.

struct debug_section_info {
  // Section file offset.
  off_t offset;
  // Section size.
  size_t size;
};

// Information we keep for an coff symbol.

struct coff_symbol {
  // The name of the symbol.
  const char *name;
  // The address of the symbol.
  uintptr_t address;
};

// Information to pass to coff_syminfo.

struct coff_syminfo_data {
  // The link to the symbols of the next module.
  struct stacktrail_list_entry link;
  // The COFF symbols, sorted by address.
  struct coff_symbol *symbols;
  // The number of symbols.
  size_t count;
};

static int coff_syminfo(struct stacktrail_state *state, uintptr_t addr,
                        stacktrail_syminfo_callback callback,
                        stacktrail_error_callback error_callback, void *data);
static int coff_update(struct stacktrail_state *state);

// The symbol callback function used as long as no module has symbols.  It looks
// for DLLs that were loaded later, and reports an error if they have none
// either.

static int coff_nosyms(struct stacktrail_state *state, uintptr_t addr,
                       stacktrail_syminfo_callback callback,
                       stacktrail_error_callback error_callback, void *data) {
  // A DLL that was loaded later may be the first module with symbols.
  if (coff_update(state)) {
    return coff_syminfo(state, addr, callback, error_callback, data);
  }
  error_callback(data, "no symbol table in PE/COFF executable", -1);
  return 0;
}

// A callback function used when we can't find any debug info.

static int coff_nodebug(struct stacktrail_state *state, uintptr_t pc,
                        stacktrail_full_callback callback,
                        stacktrail_error_callback error_callback, void *data) {
  return stacktrail_symbol_fileline(
      state, pc, coff_nosyms,
      "no debug info in PE/COFF executable (make sure to compile with -g)",
      callback, error_callback, data);
}

// Read a potentially unaligned 4 byte word at P, using native endianness.

static uint32_t coff_read4(const unsigned char *p) {
  uint32_t res;

  memcpy(&res, p, 4);
  return res;
}

// Read a potentially unaligned 2 byte word at P, using native endianness.
// All 2 byte word in symbols are always aligned, but for coherency all
// fields are declared as char arrays.

static uint16_t coff_read2(const unsigned char *p) {
  uint16_t res;

  memcpy(&res, p, sizeof(res));
  return res;
}

// Return the length (without the trailing 0) of a COFF short name.

static size_t coff_short_name_len(const char *name) {
  int i;

  for (i = 0; i < 8; i++) {
    if (name[i] == 0) {
      return (size_t)i;
    }
  }
  return 8;
}

// Return true iff COFF short name CNAME is the same as NAME (a NUL-terminated
// string).

static int coff_short_name_eq(const char *name, const char *cname) {
  int i;

  for (i = 0; i < 8; i++) {
    if (name[i] != cname[i]) {
      return 0;
    }
    if (name[i] == 0) {
      return 1;
    }
  }
  return name[8] == 0;
}

// Return true iff NAME is the same as the string at offset OFF of the string
// table STRTAB, which has STRTAB_SIZE bytes and ends with a zero byte.  The
// table is NULL if the file has none.

static int coff_long_name_eq(const char *name, unsigned int off,
                             const char *strtab, size_t strtab_size) {
  if (strtab == NULL || off >= strtab_size) {
    return 0;
  }
  return strcmp(name, strtab + off) == 0;
}

// Compare struct coff_symbol for qsort.

static int coff_symbol_compare(const void *v1, const void *v2) {
  const struct coff_symbol *e1 = (const struct coff_symbol *)v1;
  const struct coff_symbol *e2 = (const struct coff_symbol *)v2;

  if (e1->address < e2->address) {
    return -1;
  }
  if (e1->address > e2->address) {
    return 1;
  }
  return 0;
}

// Convert SYM to internal (and aligned) format ISYM, using string table
// from STRTAB and STRTAB_SIZE, and number of sections SECTS_NUM.
// Return -1 in case of error (invalid section number or string index).

static int coff_expand_symbol(b_coff_internal_symbol *isym,
                              const b_coff_external_symbol *sym,
                              uint16_t sects_num, const unsigned char *strtab,
                              size_t strtab_size) {
  isym->type = coff_read2(sym->type);
  isym->sec = (int16_t)coff_read2(sym->section_number);
  isym->sc = sym->storage_class;

  if (isym->sec > 0 && (uint16_t)isym->sec > sects_num) {
    return -1;
  }
  if (sym->name.short_name[0] != 0) {
    isym->name = sym->name.short_name;
  } else {
    uint32_t off = coff_read4(sym->name.long_name.off);

    if (off >= strtab_size) {
      return -1;
    }
    // A string table that contains nothing but its length is not read.
    isym->name = strtab == NULL ? "" : (const char *)strtab + off;
  }
  return 0;
}

// Return true iff SYM is a defined symbol for a function.  Data symbols
// aren't considered because they aren't easily identified (same type as
// section names, presence of symbols defined by the linker script).

static int coff_is_function_symbol(const b_coff_internal_symbol *isym) {
  return (isym->type >> N_TBSHFT) == IMAGE_SYM_DTYPE_FUNCTION && isym->sec > 0;
}

// Initialize the symbol table info for coff_syminfo.

static int coff_initialize_syminfo(
    struct stacktrail_state *state, struct stacktrail_base_address base_address,
    int is_64, const b_coff_section_header *sects, size_t sects_num,
    const b_coff_external_symbol *syms, size_t syms_size,
    const unsigned char *strtab, size_t strtab_size,
    stacktrail_error_callback error_callback, void *data,
    struct coff_syminfo_data *sdata) {
  size_t syms_count;
  char *coff_symstr;
  size_t coff_symstr_len;
  size_t coff_symbol_count;
  size_t coff_symbol_size;
  struct coff_symbol *coff_symbols;
  struct coff_symbol *coff_sym;
  char *coff_str;
  uint32_t image_end;
  size_t i;

  syms_count = syms_size / SYM_SZ;

  // We only care about function symbols.  Count them.  Also count size of
  // strings for in-symbol names.
  coff_symbol_count = 0;
  coff_symstr_len = 0;
  for (i = 0; i < syms_count; ++i) {
    const b_coff_external_symbol *asym = &syms[i];
    b_coff_internal_symbol isym;

    if (coff_expand_symbol(&isym, asym, (uint16_t)sects_num, strtab,
                           strtab_size) < 0) {
      error_callback(data, "invalid section or offset in coff symbol", 0);
      return 0;
    }
    if (coff_is_function_symbol(&isym)) {
      ++coff_symbol_count;
      if (asym->name.short_name[0] != 0) {
        coff_symstr_len += coff_short_name_len(asym->name.short_name) + 1;
      }
    }

    i += asym->number_of_aux_symbols;
  }

  coff_symbol_size = (coff_symbol_count + 1) * sizeof(struct coff_symbol);
  coff_symbols = ((struct coff_symbol *)stacktrail_alloc(
      state, coff_symbol_size, error_callback, data));
  if (coff_symbols == NULL) {
    return 0;
  }

  // Allocate memory for symbols strings.
  if (coff_symstr_len > 0) {
    coff_symstr = ((char *)stacktrail_alloc(state, coff_symstr_len,
                                            error_callback, data));
    if (coff_symstr == NULL) {
      stacktrail_free(state, coff_symbols, coff_symbol_size, error_callback,
                      data);
      return 0;
    }
  } else {
    coff_symstr = NULL;
  }

  // Copy symbols.
  coff_sym = coff_symbols;
  coff_str = coff_symstr;
  for (i = 0; i < syms_count; ++i) {
    const b_coff_external_symbol *asym = &syms[i];
    b_coff_internal_symbol isym;

    if (coff_expand_symbol(&isym, asym, (uint16_t)sects_num, strtab,
                           strtab_size)) {
      // Should not fail, as it was already tested in the previous
      // loop.
      abort();
    }
    if (coff_is_function_symbol(&isym)) {
      const char *name;
      int16_t secnum;

      if (asym->name.short_name[0] != 0) {
        size_t len = coff_short_name_len(isym.name);
        name = coff_str;
        // COFF_STR is not null: the first loop has counted this name.
        // NOLINTNEXTLINE(clang-analyzer-core.NonNullParamChecker)
        memcpy(coff_str, isym.name, len);
        coff_str[len] = 0;
        coff_str += len + 1;
      } else {
        name = isym.name;
      }

      if (!is_64) {
        // Strip leading '_'.
        // NOLINTNEXTLINE(clang-analyzer-core.NullDereference): as above.
        if (name[0] == '_') {
          name++;
        }
      }

      // Symbol value is section relative, so we need to read the address
      // of its section.
      secnum = (int16_t)coff_read2(asym->section_number);

      coff_sym->name = name;
      coff_sym->address = stacktrail_add_base(
          (coff_read4(asym->value) + sects[secnum - 1].virtual_address),
          base_address);
      coff_sym++;
    }

    i += asym->number_of_aux_symbols;
  }

  // End of symbols marker.  COFF symbols have no size, so the last one goes
  // up to the end of the image: what is behind it belongs to another module.
  image_end = 0;
  for (i = 0; i < sects_num; ++i) {
    const uint32_t size = sects[i].virtual_size != 0
                              ? sects[i].virtual_size
                              : sects[i].size_of_raw_data;
    const uint32_t end = sects[i].virtual_address + size;

    if (end > image_end) {
      image_end = end;
    }
  }
  coff_sym->name = NULL;
  coff_sym->address = stacktrail_add_base(image_end, base_address);

  stacktrail_qsort(coff_symbols, coff_symbol_count, sizeof(struct coff_symbol),
                   coff_symbol_compare);

  sdata->symbols = coff_symbols;
  sdata->count = coff_symbol_count;

  return 1;
}

// Compare an ADDR against a coff_symbol for bsearch.  We allocate one
// extra entry in the array so that this can look safely at the next
// entry.

static int coff_symbol_search(const void *vkey, const void *ventry) {
  const uintptr_t *key = (const uintptr_t *)vkey;
  const struct coff_symbol *entry = (const struct coff_symbol *)ventry;
  uintptr_t addr;

  addr = *key;
  if (addr < entry->address) {
    return -1;
  }
  if (addr >= entry[1].address) {
    return 1;
  }
  return 0;
}

// Return the symbol name and value for an ADDR.

static int coff_syminfo(
    struct stacktrail_state *state, uintptr_t addr,
    stacktrail_syminfo_callback callback,
    stacktrail_error_callback error_callback ATTRIBUTE_UNUSED, void *data) {
  struct stacktrail_list_entry *entry;
  struct coff_symbol *sym = NULL;

  (void)coff_update(state);

  for (entry = stacktrail_list_load(state, &state->syminfo_data); entry != NULL;
       entry = stacktrail_list_load(state, &entry->next)) {
    const struct coff_syminfo_data *sdata =
        (const struct coff_syminfo_data *)entry;

    sym = ((struct coff_symbol *)bsearch(&addr, sdata->symbols, sdata->count,
                                         sizeof(struct coff_symbol),
                                         coff_symbol_search));
    if (sym != NULL) {
      break;
    }
  }

  if (sym == NULL) {
    stacktrail_report_symbol(state, callback, data, addr, NULL, 0, 0);
  } else {
    stacktrail_report_symbol(state, callback, data, addr, sym->name,
                             sym->address, 0);
  }
  return 1;
}

#ifdef HAVE_WINDOWS_H

// The offset of the size of the image in the optional header, which is the same
// for 32 and 64 bits.

enum { SIZE_OF_IMAGE_OFFSET = 56 };

// Record the module HANDLE, whose file has the optional header OPT_HDR with
// OPT_HDR_SIZE bytes and prefers the address IMAGE_BASE.  Return whether that
// worked.

static int coff_add_segment(struct stacktrail_state *state, HMODULE handle,
                            const b_coff_optional_header *opt_hdr,
                            size_t opt_hdr_size, uintptr_t image_base,
                            stacktrail_error_callback error_callback,
                            void *data) {
  char *filename;

  if (opt_hdr_size < SIZE_OF_IMAGE_OFFSET + 4) {
    return 0;
  }
  filename = stacktrail_module_path(state, handle, error_callback, data);
  return filename != NULL &&
         stacktrail_add_segment(
             state, filename, NULL, (uintptr_t)handle,
             coff_read4((const unsigned char *)opt_hdr + SIZE_OF_IMAGE_OFFSET),
             image_base, error_callback, data);
}

#endif  // defined(HAVE_WINDOWS_H)

// The parts of a file that are in the lists of the state.

struct coff_parts {
  int has_segment;
  int has_symbols;
  int has_debug_info;
};

// Add the backtrace data for one PE/COFF file.  Returns 1 on success,
// 0 on failure (in both cases descriptor is closed).  Leaves out what an
// earlier call has added according to PARTS, and updates PARTS, also on
// failure.  MODULE_HANDLE is the address where the file is loaded, or 0 for the
// preferred one.

static int coff_add(struct stacktrail_state *state, int descriptor,
                    stacktrail_error_callback error_callback, void *data,
                    fileline *fileline_fn, struct coff_parts *parts,
                    uintptr_t module_handle) {
  struct stacktrail_view fhdr_view;
  off_t fhdr_off;
  int magic_ok;
  b_coff_file_header fhdr;
  off_t opt_sects_off;
  size_t opt_sects_size;
  unsigned int sects_num;
  struct stacktrail_view sects_view;
  int sects_view_valid;
  const b_coff_optional_header *opt_hdr;
  const b_coff_section_header *sects;
  struct stacktrail_view str_view;
  int str_view_valid;
  size_t str_size;
  off_t str_off;
  struct stacktrail_view syms_view;
  off_t syms_off;
  uint64_t syms_size;
  int syms_view_valid;
  unsigned int syms_num;
  unsigned int i;
  struct debug_section_info sections[DEBUG_MAX];
  off_t min_offset;
  off_t max_offset;
  struct stacktrail_view debug_view;
  int debug_view_valid;
  int is_64;
  struct stacktrail_base_address image_base;
  struct stacktrail_base_address module_base;
  struct stacktrail_base_address base_address;
  struct dwarf_sections dwarf_sections;

  sects_view_valid = 0;
  syms_view_valid = 0;
  memset(&str_view, 0, sizeof str_view);
  str_view_valid = 0;
  debug_view_valid = 0;

  // Map the MS-DOS stub (if any) and extract file header offset.
  if (!stacktrail_get_view(state, descriptor, 0, 0x40, error_callback, data,
                           &fhdr_view)) {
    goto fail;
  }

  {
    const unsigned char *vptr = fhdr_view.data;

    if (vptr[0] == 'M' && vptr[1] == 'Z') {
      fhdr_off = coff_read4(vptr + 0x3c);
    } else {
      fhdr_off = 0;
    }
  }

  stacktrail_release_view(state, &fhdr_view, error_callback, data);

  // Map the coff file header.
  if (!stacktrail_get_view(state, descriptor, fhdr_off,
                           sizeof(b_coff_file_header) + 4, error_callback, data,
                           &fhdr_view)) {
    goto fail;
  }

  if (fhdr_off != 0) {
    const char *magic = (const char *)fhdr_view.data;
    magic_ok = memcmp(magic, "PE\0", 4) == 0;
    fhdr_off += 4;

    memcpy(&fhdr, (const unsigned char *)fhdr_view.data + 4, sizeof fhdr);
  } else {
    memcpy(&fhdr, fhdr_view.data, sizeof fhdr);
    // A COFF file without the header of PE starts with the machine, and no
    // machine is known here: such files are not supported.
    magic_ok = 0;
  }
  stacktrail_release_view(state, &fhdr_view, error_callback, data);

  if (!magic_ok) {
    error_callback(data, "executable file is not COFF", 0);
    goto fail;
  }

  sects_num = fhdr.number_of_sections;
  syms_num = fhdr.number_of_symbols;

  opt_sects_off = (off_t)((size_t)fhdr_off + sizeof(fhdr));
  opt_sects_size = (fhdr.size_of_optional_header +
                    sects_num * sizeof(b_coff_section_header));

  // Read the optional header and the section headers.

  if (!stacktrail_get_view(state, descriptor, opt_sects_off, opt_sects_size,
                           error_callback, data, &sects_view)) {
    goto fail;
  }
  sects_view_valid = 1;
  opt_hdr = (const b_coff_optional_header *)sects_view.data;
  sects =
      (const b_coff_section_header *)((const unsigned char *)sects_view.data +
                                      fhdr.size_of_optional_header);

  is_64 = 0;
  memset(&image_base, 0, sizeof image_base);
  if (fhdr.size_of_optional_header > sizeof(*opt_hdr)) {
    if (opt_hdr->magic == PE_MAGIC) {
      image_base.m = opt_hdr->u.pe.image_base;
    } else if (opt_hdr->magic == PEP_MAGIC) {
      image_base.m = opt_hdr->u.pep.image_base;
      is_64 = 1;
    } else {
      error_callback(data, "bad magic in PE optional header", 0);
      goto fail;
    }
  }

#ifdef HAVE_WINDOWS_H
  if (module_handle != 0 && !parts->has_segment) {
    parts->has_segment = coff_add_segment(state, (HMODULE)module_handle,
                                          opt_hdr, fhdr.size_of_optional_header,
                                          image_base.m, error_callback, data);
  }
#endif

  // Read the symbol table and the string table.

  if (fhdr.pointer_to_symbol_table == 0) {
    // No symbol table, no string table.
    str_size = 0;
    syms_num = 0;
    syms_size = 0;
  } else {
    // Symbol table is followed by the string table.  The string table
    // starts with its length (on 4 bytes).
    // Map the symbol table and the length of the string table.
    syms_off = fhdr.pointer_to_symbol_table;
    syms_size = (uint64_t)syms_num * SYM_SZ;

    if (!stacktrail_get_view(state, descriptor, syms_off, syms_size + 4,
                             error_callback, data, &syms_view)) {
      goto fail;
    }
    syms_view_valid = 1;

    str_size = coff_read4((const unsigned char *)syms_view.data + syms_size);

    str_off = (off_t)((uint64_t)syms_off + syms_size);

    if (str_size > 4) {
      // Map string table (including the length word).

      if (!stacktrail_get_view(state, descriptor, str_off, str_size,
                               error_callback, data, &str_view)) {
        goto fail;
      }
      str_view_valid = 1;
      if (((const char *)str_view.data)[str_size - 1] != '\0') {
        error_callback(data, "COFF string table is not terminated", 0);
        goto fail;
      }
    }
  }

  memset(sections, 0, sizeof sections);

  // Look for the DWARF sections.
  for (i = 0; i < sects_num; ++i) {
    const b_coff_section_header *s = sects + i;
    unsigned int name_off;
    int j;

    if (s->name[0] == '/') {
      // Extended section name.
      char digits[sizeof s->name];
      memcpy(digits, s->name + 1, sizeof digits - 1);
      digits[sizeof digits - 1] = '\0';
      name_off = (unsigned int)atoi(digits);
    } else {
      name_off = 0;
    }

    for (j = 0; j < (int)DEBUG_MAX; ++j) {
      const char *dbg_name = debug_section_names[j];
      int match;

      if (name_off != 0) {
        match =
            coff_long_name_eq(dbg_name, name_off,
                              str_view_valid ? str_view.data : NULL, str_size);
      } else {
        match = coff_short_name_eq(dbg_name, s->name);
      }
      if (match) {
        sections[j].offset = s->pointer_to_raw_data;
        sections[j].size = s->virtual_size <= s->size_of_raw_data
                               ? s->virtual_size
                               : s->size_of_raw_data;
        if (sections[j].size != 0 &&
            !stacktrail_is_file_range(s->pointer_to_raw_data,
                                      sections[j].size)) {
          error_callback(data, "COFF debug section out of range", 0);
          goto fail;
        }
        break;
      }
    }
  }

  if (syms_num != 0 && !parts->has_symbols) {
    struct coff_syminfo_data *sdata;

    // Use the address where the module was loaded, which differs from
    // the preferred address with ASLR.
    module_base = image_base;
    if (module_handle != 0) {
      module_base.m = module_handle;
    }

    sdata = ((struct coff_syminfo_data *)stacktrail_alloc(
        state, sizeof *sdata, error_callback, data));
    if (sdata == NULL) {
      goto fail;
    }

    if (!coff_initialize_syminfo(state, module_base, is_64, sects, sects_num,
                                 syms_view.data, (size_t)syms_size,
                                 str_view.data, str_size, error_callback, data,
                                 sdata)) {
      stacktrail_free(state, sdata, sizeof *sdata, error_callback, data);
      goto fail;
    }

    parts->has_symbols = 1;

    stacktrail_list_append(state, &state->syminfo_data, &sdata->link);

    // The names in the list point into the string table, so it has to stay,
    // even if a later step fails.
    str_view_valid = 0;
  }

  stacktrail_release_view(state, &sects_view, error_callback, data);
  sects_view_valid = 0;
  if (syms_view_valid) {
    stacktrail_release_view(state, &syms_view, error_callback, data);
    syms_view_valid = 0;
  }
  // Without new symbols, only the names of the sections were needed.
  if (str_view_valid) {
    stacktrail_release_view(state, &str_view, error_callback, data);
    str_view_valid = 0;
  }

  // Read all the debug sections in a single view, since they are
  // probably adjacent in the file.  The state keeps this view, unless the
  // sections cannot be used.

  min_offset = 0;
  max_offset = 0;
  for (i = 0; i < (int)DEBUG_MAX; ++i) {
    off_t end;

    if (sections[i].size == 0) {
      continue;
    }
    if (min_offset == 0 || sections[i].offset < min_offset) {
      min_offset = sections[i].offset;
    }
    end = sections[i].offset + (off_t)sections[i].size;
    if (end > max_offset) {
      max_offset = end;
    }
  }
  if (min_offset == 0 || max_offset == 0 || parts->has_debug_info) {
    stacktrail_close(descriptor, error_callback, data);
    *fileline_fn = coff_nodebug;
    return 1;
  }

  if (!stacktrail_get_view(state, descriptor, min_offset,
                           (uint64_t)(max_offset - min_offset), error_callback,
                           data, &debug_view)) {
    goto fail;
  }
  debug_view_valid = 1;

  // We've read all we need from the executable.  An error is reported, but
  // it doesn't concern the data, and the descriptor is closed anyway.
  stacktrail_close(descriptor, error_callback, data);
  descriptor = -1;

  for (i = 0; i < (int)DEBUG_MAX; ++i) {
    size_t size = sections[i].size;
    dwarf_sections.size[i] = size;
    if (size == 0) {
      dwarf_sections.data[i] = NULL;
    } else {
      dwarf_sections.data[i] = ((const unsigned char *)debug_view.data +
                                (sections[i].offset - min_offset));
    }
  }

  memset(&base_address, 0, sizeof base_address);
  if (module_handle != 0) {
    base_address.m = module_handle - image_base.m;
  }

  if (!stacktrail_dwarf_add(
          state, base_address, &dwarf_sections,
          0,     // is_bigendian: PE/COFF targets are little-endian
          NULL,  // altlink
          error_callback, data, fileline_fn,
          NULL)) {  // returned fileline_entry
    goto fail;
  }

  parts->has_debug_info = 1;

  return 1;

fail:
  if (sects_view_valid) {
    stacktrail_release_view(state, &sects_view, error_callback, data);
  }
  if (str_view_valid) {
    stacktrail_release_view(state, &str_view, error_callback, data);
  }
  if (syms_view_valid) {
    stacktrail_release_view(state, &syms_view, error_callback, data);
  }
  if (debug_view_valid) {
    stacktrail_release_view(state, &debug_view, error_callback, data);
  }
  if (descriptor != -1) {
    stacktrail_close(descriptor, error_callback, data);
  }
  return 0;
}

#ifdef HAVE_PSAPI_H

// The error callback for one module and its argument, and whether something was
// missing that can be there later: memory, or a free file descriptor.

struct coff_module_errors {
  stacktrail_error_callback error_callback;
  void *data;
  int is_temporary;
};

static void coff_module_error(void *data, const char *msg, int errnum) {
  struct coff_module_errors *errors = (struct coff_module_errors *)data;

  if (errnum == ENOMEM || errnum == EMFILE || errnum == ENFILE) {
    errors->is_temporary = 1;
  }
  errors->error_callback(errors->data, msg, errnum);
}

// A module that was read, or whose file could not be read.  Other threads can
// see it as soon as it is in the list, so it does not change any more.

struct coff_known_module {
  struct coff_known_module *next;
  HMODULE handle;
  // Whether something was missing that can be there later.  A module that is
  // read again then gets a further entry.
  int is_incomplete;
  struct coff_parts parts;
  // Long paths are cut off.
  wchar_t path[MAX_PATH];
};

// The number of DLLs that can be loaded between two lookups before all
// modules have to be listed.

#  define COFF_LOADED_MAX 256u

// What a state needs to read modules later: those of which something was
// missing and, in a threaded state for the program, the DLLs that it loads.
// Each state has its own.

struct coff_follower {
  // The followers of this copy of libstacktrail that are registered.
  struct coff_follower *next;
  LDR_UNREGISTER_FUNCTION unregister_func;
  PVOID cookie;
  // The last DLLs that were loaded: number N is in loaded[N % COFF_LOADED_MAX].
  // The first NUMBER_READ of all NUMBER_LOADED ones were read.
  HMODULE loaded[COFF_LOADED_MAX];
  unsigned int number_loaded;
  unsigned int number_read;
  // Whether something was missing when all modules were read at the start.
  int is_start_incomplete;
  // The list only grows.
  struct coff_known_module *known;
  // The first entry of the list: the module that the state was made for.
  struct coff_known_module main_module;
};

static struct coff_follower *coff_followers;

// Set PATH, of MAX_PATH characters, to the path of the module HANDLE.  Return 0
// if it is not loaded any more.

static int coff_module_path(HMODULE handle, wchar_t *path) {
  if (GetModuleFileNameW(handle, path, MAX_PATH) == 0) {
    return 0;
  }
  path[MAX_PATH - 1] = L'\0';
  return 1;
}

// Return what FOLLOWER knows about the module HANDLE with PATH, or NULL.
// Another DLL may have been loaded at the address of one that is gone.

static const struct coff_known_module *coff_find_known(
    const struct coff_follower *follower, HMODULE handle, const wchar_t *path) {
  const struct coff_known_module *found = NULL;
  const struct coff_known_module *known;

  // The last entry comes first, but with several threads, it can be an
  // incomplete one behind the complete one of another thread.
  for (known = stacktrail_atomic_load_pointer(&follower->known); known != NULL;
       known = known->next) {
    if (known->handle == handle && wcscmp(known->path, path) == 0) {
      if (!known->is_incomplete) {
        return known;
      }
      if (found == NULL) {
        found = known;
      }
    }
  }
  return found;
}

static void coff_remember(struct coff_follower *follower,
                          struct coff_known_module *known) {
  do {
    known->next = stacktrail_atomic_load_pointer(&follower->known);
  } while (!stacktrail_sync_bool_compare_and_swap(&follower->known, known->next,
                                                  known));
}

// Read the file of the module HANDLE, except for what PARTS says that it was
// read before, and update PARTS.  Return 0 if something was missing for a
// reason that can be gone later, and else 1.

static int coff_read_module(struct stacktrail_state *state, HMODULE handle,
                            stacktrail_error_callback error_callback,
                            void *data, fileline *fileline_fn,
                            struct coff_parts *parts) {
  struct coff_module_errors errors = {error_callback, data, 0};
  const int had_debug_info = parts->has_debug_info;
  fileline module_fileline_fn;
  int descriptor;

  descriptor =
      stacktrail_open_module(state, handle, coff_module_error, &errors, NULL);
  if (descriptor >= 0) {
    (void)coff_add(state, descriptor, coff_module_error, &errors,
                   &module_fileline_fn, parts, (uintptr_t)handle);
    if (parts->has_debug_info && !had_debug_info) {
      *fileline_fn = module_fileline_fn;
    }
  }
  return !errors.is_temporary ||
         (parts->has_segment && parts->has_symbols && parts->has_debug_info);
}

// Read the module HANDLE unless FOLLOWER knows all of it.  FOLLOWER is NULL if
// there was no memory for it.  Set *FOUND_SYM if there are symbols, and
// *FILELINE_FN if there is debug info.  Return 0 if something was missing for a
// reason that can be gone later, so that it is worth another try, and else 1.

static int coff_add_module(struct stacktrail_state *state,
                           struct coff_follower *follower, HMODULE handle,
                           stacktrail_error_callback error_callback, void *data,
                           fileline *fileline_fn, int *found_sym) {
  struct coff_parts parts = {0, 0, 0};
  struct coff_parts old_parts;
  struct coff_known_module *known = NULL;
  wchar_t path_now[MAX_PATH];
  int is_done;

  if (follower != NULL) {
    wchar_t path[MAX_PATH];
    const struct coff_known_module *old;

    if (!coff_module_path(handle, path)) {
      return 1;
    }
    old = coff_find_known(follower, handle, path);
    if (old != NULL) {
      if (!old->is_incomplete) {
        return 1;
      }
      parts = old->parts;
    }
    // Before the module is read: without a note of what is in the lists, the
    // next try would add it again.
    known = ((struct coff_known_module *)stacktrail_alloc(
        state, sizeof *known, error_callback, data));
    if (known == NULL) {
      return 0;
    }
    known->handle = handle;
    memcpy(known->path, path, sizeof known->path);
  }

  old_parts = parts;
  is_done = coff_read_module(state, handle, error_callback, data, fileline_fn,
                             &parts);
  if (parts.has_symbols) {
    *found_sym = 1;
  }
  if (known == NULL) {
    return is_done;
  }

  // Not before it is read: another thread would go on without it.  Two
  // threads can read a module twice, which costs memory only.  And not if it
  // was unloaded in between: maybe another file was read, or none.
  known->is_incomplete = !is_done;
  known->parts = parts;
  if ((is_done || memcmp(&parts, &old_parts, sizeof parts) != 0) &&
      coff_module_path(handle, path_now) &&
      wcscmp(known->path, path_now) == 0) {
    coff_remember(follower, known);
  } else {
    stacktrail_free(state, known, sizeof *known, error_callback, data);
  }
  return is_done;
}

// Read all loaded modules except MAIN_HANDLE like coff_add_module.  Return 0 if
// another try can find more, and else 1.

static int coff_add_modules(struct stacktrail_state *state,
                            struct coff_follower *follower,
                            uintptr_t main_handle,
                            stacktrail_error_callback error_callback,
                            void *data, fileline *fileline_fn, int *found_sym) {
  HMODULE *modules;
  DWORD size;
  DWORD needed;
  DWORD i;
  int failures;
  int is_done = 1;

  // CreateToolhelp32Snapshot would leave out a DLL whose path is longer than
  // MAX_PATH.
  size = 256 * sizeof *modules;
  failures = 0;
  while (1) {
    modules = (HMODULE *)stacktrail_alloc(state, size, error_callback, data);
    if (modules == NULL) {
      return 0;
    }
    needed = 0;
    if (!EnumProcessModules(GetCurrentProcess(), modules, size, &needed)) {
      // The list may have changed while it was read.
      if (++failures == 10) {
        stacktrail_free(state, modules, size, error_callback, data);
        return 0;
      }
      needed = size;
    } else if (needed <= size) {
      break;
    }
    stacktrail_free(state, modules, size, error_callback, data);
    size = needed;
  }

  for (i = 0; i < needed / sizeof *modules; ++i) {
    if ((uintptr_t)modules[i] != main_handle) {
      is_done &= coff_add_module(state, follower, modules[i], error_callback,
                                 data, fileline_fn, found_sym);
    }
  }

  stacktrail_free(state, modules, size, error_callback, data);
  return is_done;
}

// Read the DLLs that were loaded since the last lookup, and what was missing
// when others were read.  Return whether there were symbols in them.  Errors
// are ignored: a lookup does not fail because of a DLL that has nothing to do
// with it.

static int coff_update(struct stacktrail_state *state) {
  struct coff_follower *follower;
  unsigned int first;
  unsigned int end;
  unsigned int read;
  unsigned int i;
  fileline fileline_fn;
  int found_sym = 0;
  int is_done = 1;
  int is_start_incomplete;

  follower = stacktrail_atomic_load_pointer(&state->follower);
  if (follower == NULL) {
    return 0;
  }
  first = stacktrail_atomic_load_int(&follower->number_read);
  end = stacktrail_atomic_load_int(&follower->number_loaded);
  is_start_incomplete =
      stacktrail_atomic_load_int(&follower->is_start_incomplete);
  if (first == end && !is_start_incomplete) {
    return 0;
  }

  // The numbers may wrap around.
  if (!is_start_incomplete && end - first <= COFF_LOADED_MAX) {
    for (i = first; i != end; ++i) {
      is_done &= coff_add_module(state, follower,
                                 stacktrail_atomic_load_pointer(
                                     &follower->loaded[i % COFF_LOADED_MAX]),
                                 stacktrail_ignore_error, NULL, &fileline_fn,
                                 &found_sym);
    }
  }
  // Some handles were overwritten, maybe while they were read.
  if (is_start_incomplete ||
      stacktrail_atomic_load_int(&follower->number_loaded) - first >
          COFF_LOADED_MAX) {
    is_done = coff_add_modules(state, follower, 0, stacktrail_ignore_error,
                               NULL, &fileline_fn, &found_sym);
  }
  if (found_sym) {
    stacktrail_store_syminfo_fn(state, coff_syminfo);
  }

  // The next lookup tries again; it finds out which modules are known.
  if (!is_done) {
    return found_sym;
  }

  if (is_start_incomplete) {
    stacktrail_atomic_store_int(&follower->is_start_incomplete, 0);
  }
  // Another thread may have read more.
  do {
    read = stacktrail_atomic_load_int(&follower->number_read);
  } while ((int)(end - read) > 0 && !stacktrail_sync_bool_compare_and_swap(
                                        &follower->number_read, read, end));
  return found_sym;
}

// The fileline function of a state with a follower.

static int coff_follow_fileline(struct stacktrail_state *state, uintptr_t pc,
                                stacktrail_full_callback callback,
                                stacktrail_error_callback error_callback,
                                void *data) {
  (void)coff_update(state);
  // This looks for line numbers itself.
  return coff_nodebug(state, pc, callback, error_callback, data);
}

// Windows calls this in the thread that loads a DLL, while it holds the lock
// of the loader.  Calling any other module here, even to allocate memory,
// can end in a deadlock, so only note the DLL.

static VOID CALLBACK dll_notification(ULONG reason,
                                      const struct dll_notification_data *dll,
                                      PVOID context) {
  struct coff_follower *follower = (struct coff_follower *)context;

  // What was read about a DLL stays when it is unloaded: another thread may be
  // reading it, and the program may still want names for old addresses.
  if (reason != LDR_DLL_NOTIFICATION_REASON_LOADED) {
    return;
  }

  // The lock keeps other threads out, so nobody else changes the number.
  stacktrail_atomic_store_pointer(
      &follower->loaded[follower->number_loaded % COFF_LOADED_MAX],
      (HMODULE)dll->dll_base);
  (void)stacktrail_sync_fetch_and_add(&follower->number_loaded, 1);
}

// Give STATE a follower, unless another thread has done so.  Return whether
// this call did it.  A lack of memory is reported, but no error: without a
// follower, the state only does not read anything later.

static int coff_create_follower(struct stacktrail_state *state,
                                stacktrail_error_callback error_callback,
                                void *data) {
  struct coff_follower *follower;

  follower = ((struct coff_follower *)stacktrail_alloc(state, sizeof *follower,
                                                       error_callback, data));
  if (follower == NULL) {
    return 0;
  }
  memset(follower, 0, sizeof *follower);
  if (!stacktrail_sync_bool_compare_and_swap(&state->follower, NULL,
                                             follower)) {
    stacktrail_free(state, follower, sizeof *follower, error_callback, data);
    return 0;
  }
  return 1;
}

// Ask Windows to call dll_notification for FOLLOWER.  If this fails, the
// follower gets no DLLs, which is not an error.

static void coff_follow(struct coff_follower *follower) {
  HMODULE nt_dll_handle;
  LDR_REGISTER_FUNCTION register_func;

  nt_dll_handle = GetModuleHandleW(L"ntdll.dll");
  if (nt_dll_handle == NULL) {
    return;
  }

  // Never register what cannot be undone, see unregister_dll_notifications.
  register_func =
      (void *)GetProcAddress(nt_dll_handle, "LdrRegisterDllNotification");
  follower->unregister_func =
      (void *)GetProcAddress(nt_dll_handle, "LdrUnregisterDllNotification");
  if (register_func == NULL || follower->unregister_func == NULL ||
      register_func(0, &dll_notification, follower, &follower->cookie) != 0) {
    return;
  }

  do {
    follower->next = stacktrail_atomic_load_pointer(&coff_followers);
  } while (!stacktrail_sync_bool_compare_and_swap(&coff_followers,
                                                  follower->next, follower));
}

// Release the follower of STATE, which has no threads.

static void coff_release_follower(struct stacktrail_state *state,
                                  stacktrail_error_callback error_callback,
                                  void *data) {
  struct coff_follower *follower = (struct coff_follower *)state->follower;
  struct coff_known_module *known = follower->known;

  while (known != NULL) {
    struct coff_known_module *next = known->next;

    if (known != &follower->main_module) {
      stacktrail_free(state, known, sizeof *known, error_callback, data);
    }
    known = next;
  }
  stacktrail_free(state, follower, sizeof *follower, error_callback, data);
  state->follower = NULL;
}

// Read the file DESCRIPTOR of the module MAIN_HANDLE and all other modules like
// stacktrail_initialize.

static int coff_initialize_modules(struct stacktrail_state *state,
                                   int descriptor, uintptr_t main_handle,
                                   stacktrail_error_callback error_callback,
                                   void *data, fileline *fileline_fn,
                                   int *found_sym) {
  struct coff_module_errors errors = {error_callback, data, 0};
  struct coff_parts parts = {0, 0, 0};
  struct coff_follower *follower;
  int is_new;
  int is_done;
  int ret;

  // Before anything is read: without a note of what is in the lists, nothing
  // can be read again.
  is_new = coff_create_follower(state, error_callback, data);
  follower = stacktrail_atomic_load_pointer(&state->follower);

  ret = coff_add(state, descriptor, coff_module_error, &errors, fileline_fn,
                 &parts, main_handle);
  // The symbols are in the list even if a later step failed.
  if (!ret && !parts.has_symbols) {
    return 0;
  }
  *found_sym = parts.has_symbols;
  is_done = !errors.is_temporary ||
            (parts.has_segment && parts.has_symbols && parts.has_debug_info);

  if (is_new) {
    struct coff_known_module *known = &follower->main_module;

    known->handle = (HMODULE)main_handle;
    known->is_incomplete = !is_done;
    known->parts = parts;
    // The file can have another spelling of the path.
    if (coff_module_path(known->handle, known->path)) {
      coff_remember(follower, known);
    }
    // A state for the symbols of a DLL does not follow what the program loads.
    // Another thread can load a DLL at any time, so STATE must allow for
    // threads, and this comes before the modules are listed.
    if (state->threaded && main_handle == (uintptr_t)GetModuleHandle(NULL)) {
      coff_follow(follower);
    }
  }

  is_done &= coff_add_modules(state, follower, main_handle, error_callback,
                              data, fileline_fn, found_sym);
  if (follower != NULL) {
    if (!is_done) {
      // What was missing is reported now, and later lookups read it.
      stacktrail_atomic_store_int(&follower->is_start_incomplete, 1);
    } else if (!state->threaded) {
      // Nothing is left to be read.
      coff_release_follower(state, error_callback, data);
    }
  }
  return 1;
}

// Runs when the module with this copy of libstacktrail is unloaded, which can
// be a plugin.  Windows would go on calling dll_notification, whose code is
// gone then, and the program would crash.  What is left of the states is lost
// like the states themselves.

__attribute__((destructor)) static void unregister_dll_notifications(void) {
  struct coff_follower *follower;
  HMODULE nt_dll_handle;
  RTL_SHUTDOWN_FUNCTION is_shutdown;

  // No other thread runs code of this module any more.
  follower = coff_followers;
  if (follower == NULL) {
    return;
  }

  // At the end of the process, a thread that no longer exists may hold the
  // lock of the registrations.  Nothing is loaded any more then.
  nt_dll_handle = GetModuleHandleW(L"ntdll.dll");
  if (nt_dll_handle != NULL) {
    is_shutdown =
        (void *)GetProcAddress(nt_dll_handle, "RtlDllShutdownInProgress");
    if (is_shutdown != NULL && is_shutdown()) {
      return;
    }
  }

  for (; follower != NULL; follower = follower->next) {
    follower->unregister_func(follower->cookie);
  }
}

#else  // !defined(HAVE_PSAPI_H)

// Only the program itself is read.

static int coff_update(struct stacktrail_state *state ATTRIBUTE_UNUSED) {
  return 0;
}

#endif  // !defined(HAVE_PSAPI_H)

#ifdef HAVE_WINDOWS_H
// Return the handle of the loaded module whose file is FILENAME, which is a
// DLL if libstacktrail is used for the symbols of a DLL.  Return the handle
// of the executable if there is no such module.

static HMODULE coff_module_handle(const char *filename) {
  char path[MAX_PATH];
  DWORD len;

  // GetModuleHandle requires backslashes, and it takes a relative name as
  // the name of any loaded module.
  len = GetFullPathNameA(filename, sizeof path, path, NULL);
  if (len > 0 && len < sizeof path) {
    HMODULE handle;

    handle = GetModuleHandleA(path);
    if (handle != NULL) {
      return handle;
    }
  }

  return GetModuleHandle(NULL);
}
#endif  // defined(HAVE_WINDOWS_H)

void stacktrail_update_modules(struct stacktrail_state *state,
                               uintptr_t addr ATTRIBUTE_UNUSED) {
  (void)coff_update(state);
}

// Read only the file DESCRIPTOR, like stacktrail_initialize.

static int coff_initialize_file(struct stacktrail_state *state,
                                const char *filename ATTRIBUTE_UNUSED,
                                int descriptor,
                                stacktrail_error_callback error_callback,
                                void *data, fileline *fileline_fn,
                                int *found_sym) {
  struct coff_parts parts = {0, 0, 0};
  // The module of the file, or 0 without Windows or with a state for a single
  // file.
  uintptr_t module_handle = 0;
  int ret;

#ifdef HAVE_WINDOWS_H
  if (!state->file_only) {
    module_handle = (uintptr_t)coff_module_handle(filename);
  }
#endif
  ret = coff_add(state, descriptor, error_callback, data, fileline_fn, &parts,
                 module_handle);
  *found_sym = parts.has_symbols;
  // The symbols are in the list even if a later step failed.
  return ret || parts.has_symbols;
}

// Initialize the backtrace data we need from a PE/COFF executable: its symbols
// and debug info and, on Windows, those of the loaded DLLs, unless the state is
// for a single file.

int stacktrail_initialize(struct stacktrail_state *state, const char *filename,
                          int descriptor,
                          stacktrail_error_callback error_callback, void *data,
                          fileline *fileline_fn) {
  int ret;
  int found_sym = 0;
  fileline coff_fileline_fn = coff_nodebug;

#ifdef HAVE_PSAPI_H
  if (!state->file_only) {
    ret = coff_initialize_modules(
        state, descriptor, (uintptr_t)coff_module_handle(filename),
        error_callback, data, &coff_fileline_fn, &found_sym);
  } else
#endif
  {
    ret = coff_initialize_file(state, filename, descriptor, error_callback,
                               data, &coff_fileline_fn, &found_sym);
  }
  if (!ret) {
    return 0;
  }

  *fileline_fn = stacktrail_publish(state, found_sym, coff_syminfo, coff_nosyms,
                                    coff_fileline_fn, coff_nodebug);
#ifdef HAVE_PSAPI_H
  if (stacktrail_atomic_load_pointer(&state->follower) != NULL) {
    *fileline_fn = coff_follow_fileline;
  }
#endif

  return 1;
}
