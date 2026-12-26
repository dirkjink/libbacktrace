// SPDX-FileCopyrightText: 2020-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Get debug data from a Mach-O file for backtraces.

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/private/platform_config.h>
#include <libstacktrail/stacktrail.h>

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#ifdef HAVE_MACH_O_DYLD_H
#  include <mach-o/dyld.h>
#endif

// Mach-O file header for a 32-bit executable.

struct macho_header_32 {
  uint32_t magic;       // Magic number (MACH_O_MH_MAGIC_32)
  uint32_t cputype;     // CPU type
  uint32_t cpusubtype;  // CPU subtype
  uint32_t filetype;    // Type of file (object, executable)
  uint32_t ncmds;       // Number of load commands
  uint32_t sizeofcmds;  // Total size of load commands
  uint32_t flags;       // Flags for special features
};

// Mach-O file header for a 64-bit executable.

struct macho_header_64 {
  uint32_t magic;       // Magic number (MACH_O_MH_MAGIC_64)
  uint32_t cputype;     // CPU type
  uint32_t cpusubtype;  // CPU subtype
  uint32_t filetype;    // Type of file (object, executable)
  uint32_t ncmds;       // Number of load commands
  uint32_t sizeofcmds;  // Total size of load commands
  uint32_t flags;       // Flags for special features
  uint32_t reserved;    // Reserved
};

// Mach-O file header for a fat executable.

struct macho_header_fat {
  uint32_t magic;      // Magic number (MACH_O_MH_(MAGIC|CIGAM)_FAT(_64)?)
  uint32_t nfat_arch;  // Number of components
};

// Values for the header magic field.

#define MACH_O_MH_MAGIC_32 0xfeedface
#define MACH_O_MH_MAGIC_64 0xfeedfacf
#define MACH_O_MH_MAGIC_FAT 0xcafebabe
#define MACH_O_MH_CIGAM_FAT 0xbebafeca
#define MACH_O_MH_MAGIC_FAT_64 0xcafebabf
#define MACH_O_MH_CIGAM_FAT_64 0xbfbafeca

// Value for the header filetype field.

#define MACH_O_MH_EXECUTE 0x02
#define MACH_O_MH_DYLIB 0x06
#define MACH_O_MH_DSYM 0x0a

// A component of a fat file.  A fat file starts with a
// macho_header_fat followed by nfat_arch instances of this
// struct.

struct macho_fat_arch {
  uint32_t cputype;     // CPU type
  uint32_t cpusubtype;  // CPU subtype
  uint32_t offset;      // File offset of this entry
  uint32_t size;        // Size of this entry
  uint32_t align;       // Alignment of this entry
};

// A component of a 64-bit fat file.  This is used if the magic field
// is MAGIC_FAT_64.  This is only used when some file size or file
// offset is too large to represent in the 32-bit format.

struct macho_fat_arch_64 {
  uint32_t cputype;     // CPU type
  uint32_t cpusubtype;  // CPU subtype
  uint64_t offset;      // File offset of this entry
  uint64_t size;        // Size of this entry
  uint32_t align;       // Alignment of this entry
  uint32_t reserved;    // Reserved
};

// Values for the fat_arch cputype field (and the header cputype
// field).

#define MACH_O_CPU_ARCH_ABI64 0x01000000

#define MACH_O_CPU_TYPE_X86 7
#define MACH_O_CPU_TYPE_ARM 12
#define MACH_O_CPU_TYPE_PPC 18

#define MACH_O_CPU_TYPE_X86_64 (MACH_O_CPU_TYPE_X86 | MACH_O_CPU_ARCH_ABI64)
#define MACH_O_CPU_TYPE_ARM64 (MACH_O_CPU_TYPE_ARM | MACH_O_CPU_ARCH_ABI64)
#define MACH_O_CPU_TYPE_PPC64 (MACH_O_CPU_TYPE_PPC | MACH_O_CPU_ARCH_ABI64)

// The bits of cpusubtype that name the variant of the processor.  The others
// are for features, such as the version of the signed pointers of arm64e.

#define MACH_O_CPU_SUBTYPE_MASK 0x00ffffffu

// The header of a load command.

struct macho_load_command {
  uint32_t cmd;      // The type of load command
  uint32_t cmdsize;  // Size in bytes of the entire command
};

// Values for the load_command cmd field.

#define MACH_O_LC_SEGMENT 0x01
#define MACH_O_LC_SYMTAB 0x02
#define MACH_O_LC_SEGMENT_64 0x19
#define MACH_O_LC_UUID 0x1b

// The length of a section or segment name.

#define MACH_O_NAMELEN (16)

// The segment with the symbols, which the system libraries share.

#define MACH_O_LINKEDIT "__LINKEDIT"

// LC_SEGMENT load command.

struct macho_segment_command {
  uint32_t cmd;                  // The type of load command (LC_SEGMENT)
  uint32_t cmdsize;              // Size in bytes of the entire command
  char segname[MACH_O_NAMELEN];  // Segment name
  uint32_t vmaddr;               // Virtual memory address
  uint32_t vmsize;               // Virtual memory size
  uint32_t fileoff;              // Offset of data to be mapped
  uint32_t filesize;             // Size of data in file
  uint32_t maxprot;              // Maximum permitted virtual protection
  uint32_t initprot;             // Initial virtual memory protection
  uint32_t nsects;               // Number of sections in this segment
  uint32_t flags;                // Flags
};

// LC_SEGMENT_64 load command.

struct macho_segment_64_command {
  uint32_t cmd;                  // The type of load command (LC_SEGMENT_64)
  uint32_t cmdsize;              // Size in bytes of the entire command
  char segname[MACH_O_NAMELEN];  // Segment name
  uint64_t vmaddr;               // Virtual memory address
  uint64_t vmsize;               // Virtual memory size
  uint64_t fileoff;              // Offset of data to be mapped
  uint64_t filesize;             // Size of data in file
  uint32_t maxprot;              // Maximum permitted virtual protection
  uint32_t initprot;             // Initial virtual memory protection
  uint32_t nsects;               // Number of sections in this segment
  uint32_t flags;                // Flags
};

// LC_SYMTAB load command.

struct macho_symtab_command {
  uint32_t cmd;      // The type of load command (LC_SYMTAB)
  uint32_t cmdsize;  // Size in bytes of the entire command
  uint32_t symoff;   // File offset of symbol table
  uint32_t nsyms;    // Number of symbols
  uint32_t stroff;   // File offset of string table
  uint32_t strsize;  // String table size
};

// The length of a Mach-O uuid.

#define MACH_O_UUID_LEN (16)

// LC_UUID load command.

struct macho_uuid_command {
  uint32_t cmd;                         // Type of load command (LC_UUID)
  uint32_t cmdsize;                     // Size in bytes of command
  unsigned char uuid[MACH_O_UUID_LEN];  // UUID
};

// 32-bit section header within a LC_SEGMENT segment.

struct macho_section {
  char sectname[MACH_O_NAMELEN];  // Section name
  char segment[MACH_O_NAMELEN];   // Segment of this section
  uint32_t addr;                  // Address in memory
  uint32_t size;                  // Section size
  uint32_t offset;                // File offset
  uint32_t align;                 // Log2 of section alignment
  uint32_t reloff;                // File offset of relocations
  uint32_t nreloc;                // Number of relocs for this section
  uint32_t flags;                 // Flags
  uint32_t reserved1;
  uint32_t reserved2;
};

// 64-bit section header within a LC_SEGMENT_64 segment.

struct macho_section_64 {
  char sectname[MACH_O_NAMELEN];  // Section name
  char segment[MACH_O_NAMELEN];   // Segment of this section
  uint64_t addr;                  // Address in memory
  uint64_t size;                  // Section size
  uint32_t offset;                // File offset
  uint32_t align;                 // Log2 of section alignment
  uint32_t reloff;                // File offset of section relocations
  uint32_t nreloc;                // Number of relocs for this section
  uint32_t flags;                 // Flags
  uint32_t reserved1;
  uint32_t reserved2;
  uint32_t reserved3;
};

// 32-bit symbol data.

struct macho_nlist {
  uint32_t n_strx;   // Index of name in string table
  uint8_t n_type;    // Type flag
  uint8_t n_sect;    // Section number
  uint16_t n_desc;   // Stabs description field
  uint32_t n_value;  // Value
};

// 64-bit symbol data.

struct macho_nlist_64 {
  uint32_t n_strx;   // Index of name in string table
  uint8_t n_type;    // Type flag
  uint8_t n_sect;    // Section number
  uint16_t n_desc;   // Stabs description field
  uint64_t n_value;  // Value
};

// Value found in nlist n_type field.

#define MACH_O_N_STAB 0xe0  // Stabs debugging symbol
#define MACH_O_N_TYPE 0x0e  // Mask for type bits

// Values found after masking with MACH_O_N_TYPE.
#define MACH_O_N_UNDF 0x00  // Undefined symbol
#define MACH_O_N_ABS 0x02   // Absolute symbol
#define MACH_O_N_SECT 0x0e  // Defined in section from n_sect field

// Information we keep for a Mach-O symbol.

struct macho_symbol {
  const char *name;   // Symbol name
  uintptr_t address;  // Symbol address
};

// Information to pass to macho_syminfo.

struct macho_syminfo_data {
  struct stacktrail_list_entry link;  // Link to the next module
  struct macho_symbol *symbols;       // Symbols sorted by address
  size_t count;                       // Number of symbols
};

// Names of sections, indexed by enum dwarf_section in internal.h.

static const char *const dwarf_section_names[DEBUG_MAX] = {
    "__debug_info",     "__debug_line",     "__debug_abbrev",
    "__debug_ranges",   "__debug_str",      "__debug_addr",
    "__debug_str_offs", "__debug_line_str", "__debug_rnglists"};

// Forward declaration.

static int macho_add(struct stacktrail_state *state, const char *filename,
                     int descriptor, off_t offset,
                     const unsigned char *match_uuid,
                     const uint32_t *match_subtype,
                     struct stacktrail_base_address base_address,
                     int skip_symtab, stacktrail_error_callback error_callback,
                     void *data, fileline *fileline_fn, int *found_sym);
static size_t macho_command_size(uint32_t cmd);

// A dummy callback function used when we can't find a symbol
// table.

static int macho_nosyms(struct stacktrail_state *state ATTRIBUTE_UNUSED,
                        uintptr_t addr ATTRIBUTE_UNUSED,
                        stacktrail_syminfo_callback callback ATTRIBUTE_UNUSED,
                        stacktrail_error_callback error_callback, void *data) {
  error_callback(data, "no symbol table in Mach-O executable", -1);
  return 0;
}

// A callback function used when we can't find any debug info.

static int macho_nodebug(struct stacktrail_state *state, uintptr_t pc,
                         stacktrail_full_callback callback,
                         stacktrail_error_callback error_callback, void *data) {
  return stacktrail_symbol_fileline(
      state, pc, macho_nosyms,
      "no debug info in Mach-O executable (make sure to compile "
      "with -g; may need to run dsymutil)",
      callback, error_callback, data);
}

// The views of the DWARF sections of a file.

struct macho_dwarf_views {
  struct stacktrail_view view[DEBUG_MAX];
  int valid[DEBUG_MAX];
};

// Release VIEWS.  This is for a file whose DWARF sections nothing refers to.

static void macho_release_dwarf_views(struct stacktrail_state *state,
                                      struct macho_dwarf_views *views,
                                      stacktrail_error_callback error_callback,
                                      void *data) {
  int i;

  for (i = 0; i < (int)DEBUG_MAX; ++i) {
    if (views->valid[i]) {
      stacktrail_release_view(state, &views->view[i], error_callback, data);
      views->valid[i] = 0;
    }
  }
}

// Add a single DWARF section to DWARF_SECTIONS and VIEWS, if we need the
// section.  Returns 1 on success, 0 on failure.

static int macho_add_dwarf_section(struct stacktrail_state *state,
                                   int descriptor, const char *sectname,
                                   off_t offset, uint64_t size,
                                   stacktrail_error_callback error_callback,
                                   void *data,
                                   struct dwarf_sections *dwarf_sections,
                                   struct macho_dwarf_views *views) {
  int i;

  for (i = 0; i < (int)DEBUG_MAX; ++i) {
    if (strncmp(sectname, dwarf_section_names[i], MACH_O_NAMELEN) == 0) {
      // The last section of a name counts.
      if (views->valid[i]) {
        stacktrail_release_view(state, &views->view[i], error_callback, data);
        views->valid[i] = 0;
        // The new one may be unreadable.
        dwarf_sections->data[i] = NULL;
        dwarf_sections->size[i] = 0;
      }

      // One view for each section, unlike the single view for ELF.

      if (!stacktrail_get_view(state, descriptor, offset, size, error_callback,
                               data, &views->view[i])) {
        return 0;
      }
      views->valid[i] = 1;
      dwarf_sections->data[i] = (const unsigned char *)views->view[i].data;
      dwarf_sections->size[i] = size;
      break;
    }
  }
  return 1;
}

// Collect DWARF sections from a DWARF segment.  Returns 1 on success,
// 0 on failure.

static int macho_add_dwarf_segment(
    struct stacktrail_state *state, int descriptor, off_t offset,
    unsigned int cmd, const char *psecs, size_t sizesecs, unsigned int nsects,
    stacktrail_error_callback error_callback, void *data,
    struct dwarf_sections *dwarf_sections, struct macho_dwarf_views *views) {
  size_t sec_header_size;
  size_t secoffset;
  unsigned int i;

  switch (cmd) {
    case MACH_O_LC_SEGMENT:
      sec_header_size = sizeof(struct macho_section);
      break;
    case MACH_O_LC_SEGMENT_64:
      sec_header_size = sizeof(struct macho_section_64);
      break;
    default:
      abort();
  }

  secoffset = 0;
  for (i = 0; i < nsects; ++i) {
    if (secoffset + sec_header_size > sizesecs) {
      error_callback(data, "section overflow within segment", 0);
      return 0;
    }

    switch (cmd) {
      case MACH_O_LC_SEGMENT: {
        struct macho_section section;

        memcpy(&section, psecs + secoffset, sizeof section);
        macho_add_dwarf_section(state, descriptor, section.sectname,
                                offset + (off_t)section.offset, section.size,
                                error_callback, data, dwarf_sections, views);
      } break;

      case MACH_O_LC_SEGMENT_64: {
        struct macho_section_64 section;

        memcpy(&section, psecs + secoffset, sizeof section);
        macho_add_dwarf_section(state, descriptor, section.sectname,
                                offset + (off_t)section.offset, section.size,
                                error_callback, data, dwarf_sections, views);
      } break;

      default:
        abort();
    }

    secoffset += sec_header_size;
  }

  return 1;
}

// Compare struct macho_symbol for qsort.

static int macho_symbol_compare(const void *v1, const void *v2) {
  const struct macho_symbol *m1 = (const struct macho_symbol *)v1;
  const struct macho_symbol *m2 = (const struct macho_symbol *)v2;

  if (m1->address < m2->address) {
    return -1;
  }
  if (m1->address > m2->address) {
    return 1;
  }
  return 0;
}

// Compare an address against a macho_symbol for bsearch.  We allocate
// one extra entry in the array so that this can safely look at the
// next entry.

static int macho_symbol_search(const void *vkey, const void *ventry) {
  const uintptr_t *key = (const uintptr_t *)vkey;
  const struct macho_symbol *entry = (const struct macho_symbol *)ventry;
  uintptr_t addr;

  addr = *key;
  if (addr < entry->address) {
    return -1;
  }
  if (entry->name[0] == '\0' && entry->address == UINTPTR_MAX) {
    return -1;
  }
  if ((entry + 1)->name[0] == '\0' && (entry + 1)->address == UINTPTR_MAX) {
    // Nothing says where the last symbol ends, so only its start is certain.
    return addr == entry->address ? 0 : -1;
  }
  if (addr >= (entry + 1)->address) {
    return 1;
  }
  return 0;
}

// Return whether the symbol type field indicates a symbol table entry
// that we care about: a function or data symbol.

static int macho_defined_symbol(uint8_t type) {
  if ((type & MACH_O_N_STAB) != 0) {
    return 0;
  }
  switch (type & MACH_O_N_TYPE) {
    case MACH_O_N_UNDF:
      return 0;
    case MACH_O_N_ABS:
      return 1;
    case MACH_O_N_SECT:
      return 1;
    default:
      return 0;
  }
}

// Add symbol table information for a Mach-O file.

static int macho_add_symtab(struct stacktrail_state *state, int descriptor,
                            struct stacktrail_base_address base_address,
                            int is_64, off_t symoff, unsigned int nsyms,
                            off_t stroff, unsigned int strsize,
                            stacktrail_error_callback error_callback,
                            void *data) {
  size_t symsize;
  struct stacktrail_view sym_view;
  int sym_view_valid;
  struct stacktrail_view str_view;
  int str_view_valid;
  size_t ndefs;
  size_t symtaboff;
  unsigned int i;
  size_t macho_symbol_size;
  struct macho_symbol *macho_symbols;
  unsigned int j;
  struct macho_syminfo_data *sdata;

  sym_view_valid = 0;
  str_view_valid = 0;
  macho_symbol_size = 0;
  macho_symbols = NULL;

  if (is_64) {
    symsize = sizeof(struct macho_nlist_64);
  } else {
    symsize = sizeof(struct macho_nlist);
  }

  if (!stacktrail_get_view(state, descriptor, symoff, (uint64_t)nsyms * symsize,
                           error_callback, data, &sym_view)) {
    goto fail;
  }
  sym_view_valid = 1;

  if (!stacktrail_get_view(state, descriptor, stroff, strsize, error_callback,
                           data, &str_view)) {
    goto fail;
  }
  str_view_valid = 1;
  if (strsize > 0 && ((const char *)str_view.data)[strsize - 1] != '\0') {
    error_callback(data, "symbol string table is not terminated", 0);
    goto fail;
  }

  ndefs = 0;
  symtaboff = 0;
  for (i = 0; i < nsyms; ++i, symtaboff += symsize) {
    if (is_64) {
      struct macho_nlist_64 nlist;

      memcpy(&nlist, (const char *)sym_view.data + symtaboff, sizeof nlist);
      if (macho_defined_symbol(nlist.n_type)) {
        ++ndefs;
      }
    } else {
      struct macho_nlist nlist;

      memcpy(&nlist, (const char *)sym_view.data + symtaboff, sizeof nlist);
      if (macho_defined_symbol(nlist.n_type)) {
        ++ndefs;
      }
    }
  }

  // Add 1 to ndefs to make room for a sentinel.
  macho_symbol_size = (ndefs + 1) * sizeof(struct macho_symbol);
  macho_symbols = ((struct macho_symbol *)stacktrail_alloc(
      state, macho_symbol_size, error_callback, data));
  if (macho_symbols == NULL) {
    goto fail;
  }

  j = 0;
  symtaboff = 0;
  for (i = 0; i < nsyms; ++i, symtaboff += symsize) {
    uint32_t strx;
    uint64_t value;
    const char *name;

    if (is_64) {
      struct macho_nlist_64 nlist;

      memcpy(&nlist, (const char *)sym_view.data + symtaboff, sizeof nlist);
      if (!macho_defined_symbol(nlist.n_type)) {
        continue;
      }

      strx = nlist.n_strx;
      value = nlist.n_value;
    } else {
      struct macho_nlist nlist;

      memcpy(&nlist, (const char *)sym_view.data + symtaboff, sizeof nlist);
      if (!macho_defined_symbol(nlist.n_type)) {
        continue;
      }

      strx = nlist.n_strx;
      value = nlist.n_value;
    }

    if (strx >= strsize) {
      error_callback(data, "symbol string index out of range", 0);
      goto fail;
    }

    name = (const char *)str_view.data + strx;
    if (name[0] == '_') {
      ++name;
    }
    macho_symbols[j].name = name;
    macho_symbols[j].address = stacktrail_add_base(value, base_address);
    ++j;
  }

  sdata = ((struct macho_syminfo_data *)stacktrail_alloc(state, sizeof *sdata,
                                                         error_callback, data));
  if (sdata == NULL) {
    goto fail;
  }

  // We need to keep the string table since it holds the names, but we
  // can release the symbol table.

  stacktrail_release_view(state, &sym_view, error_callback, data);

  // Add a trailing sentinel symbol.
  macho_symbols[j].name = "";
  macho_symbols[j].address = UINTPTR_MAX;

  stacktrail_qsort(macho_symbols, ndefs + 1, sizeof(struct macho_symbol),
                   macho_symbol_compare);

  sdata->symbols = macho_symbols;
  sdata->count = ndefs;

  stacktrail_list_append(state, &state->syminfo_data, &sdata->link);

  return 1;

fail:
  if (macho_symbols != NULL) {
    stacktrail_free(state, macho_symbols, macho_symbol_size, error_callback,
                    data);
  }
  if (sym_view_valid) {
    stacktrail_release_view(state, &sym_view, error_callback, data);
  }
  if (str_view_valid) {
    stacktrail_release_view(state, &str_view, error_callback, data);
  }
  return 0;
}

// Return the symbol name and value for an ADDR.

static int macho_syminfo(
    struct stacktrail_state *state, uintptr_t addr,
    stacktrail_syminfo_callback callback,
    stacktrail_error_callback error_callback ATTRIBUTE_UNUSED, void *data) {
  struct stacktrail_list_entry *entry;
  struct macho_symbol *sym;

  sym = NULL;
  for (entry = stacktrail_list_load(state, &state->syminfo_data); entry != NULL;
       entry = stacktrail_list_load(state, &entry->next)) {
    const struct macho_syminfo_data *sdata =
        (const struct macho_syminfo_data *)entry;

    sym = ((struct macho_symbol *)bsearch(&addr, sdata->symbols, sdata->count,
                                          sizeof(struct macho_symbol),
                                          macho_symbol_search));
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

// Return whether the Mach-O file at OFFSET has the UUID MATCH_UUID.  An error
// is reported and counts as no.

static int macho_has_uuid(struct stacktrail_state *state, int descriptor,
                          off_t offset, const unsigned char *match_uuid,
                          stacktrail_error_callback error_callback,
                          void *data) {
  struct stacktrail_view view;
  struct macho_header_32 header;
  size_t header_size;
  size_t cmdoffset;
  unsigned int i;
  int found;

  if (!stacktrail_get_view(state, descriptor, offset, sizeof header,
                           error_callback, data, &view)) {
    return 0;
  }
  memcpy(&header, view.data, sizeof header);
  stacktrail_release_view(state, &view, error_callback, data);

  if (header.magic == MACH_O_MH_MAGIC_32) {
    header_size = sizeof(struct macho_header_32);
  } else if (header.magic == MACH_O_MH_MAGIC_64) {
    header_size = sizeof(struct macho_header_64);
  } else {
    return 0;
  }

  if (!stacktrail_get_view(state, descriptor,
                           (off_t)((uint64_t)offset + header_size),
                           header.sizeofcmds, error_callback, data, &view)) {
    return 0;
  }

  found = 0;
  cmdoffset = 0;
  for (i = 0; i < header.ncmds; ++i) {
    struct macho_load_command load_command;
    const char *pcmd;

    if (header.sizeofcmds - cmdoffset < sizeof load_command) {
      break;
    }
    pcmd = (const char *)view.data + cmdoffset;
    memcpy(&load_command, pcmd, sizeof load_command);
    if (load_command.cmdsize < macho_command_size(load_command.cmd) ||
        load_command.cmdsize > header.sizeofcmds - cmdoffset) {
      break;
    }
    if (load_command.cmd == MACH_O_LC_UUID) {
      struct macho_uuid_command uuidcmd;

      memcpy(&uuidcmd, pcmd, sizeof uuidcmd);
      found = memcmp(match_uuid, &uuidcmd.uuid[0], MACH_O_UUID_LEN) == 0;
      break;
    }
    cmdoffset += load_command.cmdsize;
  }

  stacktrail_release_view(state, &view, error_callback, data);
  return found;
}

// Look through a fat file to find the relevant executable.  Returns 1
// on success, 0 on failure (in both cases descriptor is closed).
//
// Several parts can be for the processor, such as arm64 and arm64e.  The one
// with MATCH_UUID or *MATCH_SUBTYPE counts, and the first one if there is
// none, or if both are NULL.

static int macho_add_fat(struct stacktrail_state *state, const char *filename,
                         int descriptor, int swapped, off_t offset,
                         const unsigned char *match_uuid,
                         const uint32_t *match_subtype,
                         struct stacktrail_base_address base_address,
                         int skip_symtab, uint32_t nfat_arch, int is_64,
                         stacktrail_error_callback error_callback, void *data,
                         fileline *fileline_fn, int *found_sym) {
  int arch_view_valid;
  unsigned int cputype;
  size_t arch_size;
  struct stacktrail_view arch_view;
  unsigned int i;
  off_t part_offset;

  arch_view_valid = 0;
  part_offset = 0;

#if LIBSTACKTRAIL_IS(CPU_X86_64)
  cputype = MACH_O_CPU_TYPE_X86_64;
#elif LIBSTACKTRAIL_IS(CPU_X86)
  cputype = MACH_O_CPU_TYPE_X86;
#elif LIBSTACKTRAIL_IS(CPU_ARM64)
  cputype = MACH_O_CPU_TYPE_ARM64;
#elif LIBSTACKTRAIL_IS(CPU_ARM)
  cputype = MACH_O_CPU_TYPE_ARM;
#elif LIBSTACKTRAIL_IS(CPU_PPC)
  cputype = MACH_O_CPU_TYPE_PPC;
#elif LIBSTACKTRAIL_IS(CPU_PPC64)
  cputype = MACH_O_CPU_TYPE_PPC64;
#else
  error_callback(data, "unknown Mach-O architecture", 0);
  goto fail;
#endif

  if (is_64) {
    arch_size = sizeof(struct macho_fat_arch_64);
  } else {
    arch_size = sizeof(struct macho_fat_arch);
  }

  if (!stacktrail_get_view(state, descriptor, offset,
                           (uint64_t)nfat_arch * arch_size, error_callback,
                           data, &arch_view)) {
    goto fail;
  }
  arch_view_valid = 1;

  for (i = 0; i < nfat_arch; ++i) {
    uint32_t fcputype;
    uint32_t fcpusubtype;
    uint64_t foffset;

    if (is_64) {
      struct macho_fat_arch_64 fat_arch_64;

      memcpy(&fat_arch_64, (const char *)arch_view.data + (i * arch_size),
             arch_size);
      fcputype = fat_arch_64.cputype;
      fcpusubtype = fat_arch_64.cpusubtype;
      foffset = fat_arch_64.offset;
      if (swapped) {
        fcputype = __builtin_bswap32(fcputype);
        fcpusubtype = __builtin_bswap32(fcpusubtype);
        foffset = __builtin_bswap64(foffset);
      }
    } else {
      struct macho_fat_arch fat_arch_32;

      memcpy(&fat_arch_32, (const char *)arch_view.data + (i * arch_size),
             arch_size);
      fcputype = fat_arch_32.cputype;
      fcpusubtype = fat_arch_32.cpusubtype;
      foffset = (uint64_t)fat_arch_32.offset;
      if (swapped) {
        fcputype = __builtin_bswap32(fcputype);
        fcpusubtype = __builtin_bswap32(fcpusubtype);
        foffset = (uint64_t)__builtin_bswap32((uint32_t)foffset);
      }
    }

    if (fcputype == cputype) {
      // Offset 0 is the fat header itself.
      if (foffset == 0) {
        error_callback(data, "Mach-O offset out of range in fat file", 0);
        goto fail;
      }
      // The first part needs no check: it counts unless another one matches.
      if (part_offset == 0) {
        part_offset = (off_t)foffset;
      } else if (match_uuid != NULL
                     ? macho_has_uuid(state, descriptor, (off_t)foffset,
                                      match_uuid, error_callback, data)
                     : (match_subtype != NULL &&
                        ((fcpusubtype ^ *match_subtype) &
                         MACH_O_CPU_SUBTYPE_MASK) == 0)) {
        part_offset = (off_t)foffset;
        break;
      }
    }
  }

  if (part_offset != 0) {
    stacktrail_release_view(state, &arch_view, error_callback, data);
    return macho_add(state, filename, descriptor, part_offset, match_uuid,
                     match_subtype, base_address, skip_symtab, error_callback,
                     data, fileline_fn, found_sym);
  }

  error_callback(data, "could not find executable in fat file", 0);

fail:
  if (arch_view_valid) {
    stacktrail_release_view(state, &arch_view, error_callback, data);
  }
  stacktrail_close(descriptor, error_callback, data);
  return 0;
}

// Look for the dsym file for FILENAME.  This is called if FILENAME
// has a UUID, but no debug info.  Returns 1 on success, also if there
// is no such file, 0 on failure.

static int macho_add_dsym(struct stacktrail_state *state, const char *filename,
                          struct stacktrail_base_address base_address,
                          const unsigned char *uuid,
                          stacktrail_error_callback error_callback, void *data,
                          fileline *fileline_fn) {
  const char *p;
  const char *dirname;
  char *diralc;
  size_t dirnamelen;
  const char *basename;
  size_t basenamelen;
  const char *dsymsuffixdir;
  size_t dsymsuffixdirlen;
  size_t dsymlen;
  char *dsym;
  char *ps;
  int d;
  int does_not_exist;
  int dummy_found_sym;

  diralc = NULL;
  dsym = NULL;
  dsymlen = 0;

  p = strrchr(filename, '/');
  if (p == NULL) {
    dirname = ".";
    dirnamelen = 1;
    basename = filename;
    basenamelen = strlen(basename);
  } else {
    dirnamelen = (size_t)(p - filename);
    diralc = stacktrail_alloc(state, dirnamelen + 1, error_callback, data);
    if (diralc == NULL) {
      goto fail;
    }
    memcpy(diralc, filename, dirnamelen);
    diralc[dirnamelen] = '\0';
    dirname = diralc;
    basename = p + 1;
    basenamelen = strlen(basename);
  }

  dsymsuffixdir = ".dSYM/Contents/Resources/DWARF/";
  dsymsuffixdirlen = strlen(dsymsuffixdir);

  dsymlen = (dirnamelen + 1 + basenamelen + dsymsuffixdirlen + basenamelen + 1);
  dsym = stacktrail_alloc(state, dsymlen, error_callback, data);
  if (dsym == NULL) {
    goto fail;
  }

  ps = dsym;
  memcpy(ps, dirname, dirnamelen);
  ps += dirnamelen;
  *ps++ = '/';
  memcpy(ps, basename, basenamelen);
  ps += basenamelen;
  memcpy(ps, dsymsuffixdir, dsymsuffixdirlen);
  ps += dsymsuffixdirlen;
  memcpy(ps, basename, basenamelen);
  ps += basenamelen;
  *ps = '\0';

  if (diralc != NULL) {
    stacktrail_free(state, diralc, dirnamelen + 1, error_callback, data);
    diralc = NULL;
  }

  d = stacktrail_open(dsym, error_callback, data, &does_not_exist);
  if (d < 0) {
    // The file does not exist, so we can't read the debug info.
    // Just return success.
    stacktrail_free(state, dsym, dsymlen, error_callback, data);
    return 1;
  }

  if (!macho_add(state, dsym, d, 0, uuid, NULL, base_address, 1, error_callback,
                 data, fileline_fn, &dummy_found_sym)) {
    goto fail;
  }

  stacktrail_free(state, dsym, dsymlen, error_callback, data);

  return 1;

fail:
  if (dsym != NULL) {
    stacktrail_free(state, dsym, dsymlen, error_callback, data);
  }
  if (diralc != NULL) {
    stacktrail_free(state, diralc, dirnamelen + 1, error_callback, data);
  }
  return 0;
}

// Return the smallest size of a load command of type CMD that macho_add can
// read.

static size_t macho_command_size(uint32_t cmd) {
  switch (cmd) {
    case MACH_O_LC_SEGMENT:
      return sizeof(struct macho_segment_command);
    case MACH_O_LC_SEGMENT_64:
      return sizeof(struct macho_segment_64_command);
    case MACH_O_LC_SYMTAB:
      return sizeof(struct macho_symtab_command);
    case MACH_O_LC_UUID:
      return sizeof(struct macho_uuid_command);
    default:
      return sizeof(struct macho_load_command);
  }
}

// Add the backtrace data for a Mach-O file.  Returns 1 on success, 0
// on failure (in both cases descriptor is closed).
//
// FILENAME: the name of the executable.
// DESCRIPTOR: an open descriptor for the executable, closed here.
// OFFSET: the offset within the file of this executable, for fat files.
// MATCH_UUID: if not NULL, UUID that must match.
// MATCH_SUBTYPE: if not NULL, the cpusubtype to look for in a fat file.
// BASE_ADDRESS: the load address of the executable.
// SKIP_SYMTAB: if non-zero, ignore the symbol table; used for dSYM files.
// FILELINE_FN: set to the fileline function, by stacktrail_dwarf_add.
// FOUND_SYM: set to non-zero if we found the symbol table.

static int macho_add(struct stacktrail_state *state, const char *filename,
                     int descriptor, off_t offset,
                     const unsigned char *match_uuid,
                     const uint32_t *match_subtype,
                     struct stacktrail_base_address base_address,
                     int skip_symtab, stacktrail_error_callback error_callback,
                     void *data, fileline *fileline_fn, int *found_sym) {
  struct stacktrail_view header_view;
  struct macho_header_32 header;
  off_t hdroffset;
  int is_64;
  struct stacktrail_view cmds_view;
  int cmds_view_valid;
  struct dwarf_sections dwarf_sections;
  struct macho_dwarf_views dwarf_views;
  int have_dwarf;
  unsigned char uuid[MACH_O_UUID_LEN];
  int have_uuid;
  size_t cmdoffset;
  unsigned int i;

  *found_sym = 0;

  cmds_view_valid = 0;
  memset(&dwarf_views, 0, sizeof dwarf_views);

  // The 32-bit and 64-bit file headers start out the same, so we can
  // just always read the 32-bit version.  A fat header is shorter but
  // it will always be followed by data, so it's OK to read extra.

  if (!stacktrail_get_view(state, descriptor, offset,
                           sizeof(struct macho_header_32), error_callback, data,
                           &header_view)) {
    goto fail;
  }

  memcpy(&header, header_view.data, sizeof header);

  stacktrail_release_view(state, &header_view, error_callback, data);

  switch (header.magic) {
    case MACH_O_MH_MAGIC_32:
      is_64 = 0;
      hdroffset = (off_t)((size_t)offset + sizeof(struct macho_header_32));
      break;
    case MACH_O_MH_MAGIC_64:
      is_64 = 1;
      hdroffset = (off_t)((size_t)offset + sizeof(struct macho_header_64));
      break;
    case MACH_O_MH_MAGIC_FAT:
    case MACH_O_MH_MAGIC_FAT_64: {
      struct macho_header_fat fat_header;

      // A fat file inside a fat file could contain itself.
      if (offset != 0) {
        error_callback(data, "fat Mach-O file inside a fat file", 0);
        goto fail;
      }

      hdroffset = (off_t)((size_t)offset + sizeof(struct macho_header_fat));
      memcpy(&fat_header, &header, sizeof fat_header);
      return macho_add_fat(state, filename, descriptor, 0, hdroffset,
                           match_uuid, match_subtype, base_address, skip_symtab,
                           fat_header.nfat_arch,
                           header.magic == MACH_O_MH_MAGIC_FAT_64,
                           error_callback, data, fileline_fn, found_sym);
    }
    case MACH_O_MH_CIGAM_FAT:
    case MACH_O_MH_CIGAM_FAT_64: {
      struct macho_header_fat fat_header;
      uint32_t nfat_arch;

      if (offset != 0) {
        error_callback(data, "fat Mach-O file inside a fat file", 0);
        goto fail;
      }

      hdroffset = (off_t)((size_t)offset + sizeof(struct macho_header_fat));
      memcpy(&fat_header, &header, sizeof fat_header);
      nfat_arch = __builtin_bswap32(fat_header.nfat_arch);
      return macho_add_fat(state, filename, descriptor, 1, hdroffset,
                           match_uuid, match_subtype, base_address, skip_symtab,
                           nfat_arch, header.magic == MACH_O_MH_CIGAM_FAT_64,
                           error_callback, data, fileline_fn, found_sym);
    }
    default:
      error_callback(data, "executable file is not in Mach-O format", 0);
      goto fail;
  }

  switch (header.filetype) {
    case MACH_O_MH_EXECUTE:
    case MACH_O_MH_DYLIB:
    case MACH_O_MH_DSYM:
      break;
    default:
      error_callback(data, "executable file is not an executable", 0);
      goto fail;
  }

  if (!stacktrail_get_view(state, descriptor, hdroffset, header.sizeofcmds,
                           error_callback, data, &cmds_view)) {
    goto fail;
  }
  cmds_view_valid = 1;

  memset(&dwarf_sections, 0, sizeof dwarf_sections);
  have_dwarf = 0;
  memset(&uuid, 0, sizeof uuid);
  have_uuid = 0;

  cmdoffset = 0;
  for (i = 0; i < header.ncmds; ++i) {
    const char *pcmd;
    struct macho_load_command load_command;

    if (cmdoffset + sizeof load_command > header.sizeofcmds) {
      break;
    }

    pcmd = (const char *)cmds_view.data + cmdoffset;
    memcpy(&load_command, pcmd, sizeof load_command);
    if (load_command.cmdsize < macho_command_size(load_command.cmd) ||
        load_command.cmdsize > header.sizeofcmds - cmdoffset) {
      error_callback(data, "Mach-O load command size out of range", 0);
      goto fail;
    }

    switch (load_command.cmd) {
      case MACH_O_LC_SEGMENT: {
        struct macho_segment_command segcmd;

        memcpy(&segcmd, pcmd, sizeof segcmd);
        if (memcmp(segcmd.segname, "__DWARF\0\0\0\0\0\0\0\0\0",
                   MACH_O_NAMELEN) == 0) {
          if (!macho_add_dwarf_segment(state, descriptor, offset,
                                       load_command.cmd, pcmd + sizeof segcmd,
                                       (load_command.cmdsize - sizeof segcmd),
                                       segcmd.nsects, error_callback, data,
                                       &dwarf_sections, &dwarf_views)) {
            goto fail;
          }
          have_dwarf = 1;
        }
      } break;

      case MACH_O_LC_SEGMENT_64: {
        struct macho_segment_64_command segcmd;

        memcpy(&segcmd, pcmd, sizeof segcmd);
        if (memcmp(segcmd.segname, "__DWARF\0\0\0\0\0\0\0\0\0",
                   MACH_O_NAMELEN) == 0) {
          if (!macho_add_dwarf_segment(state, descriptor, offset,
                                       load_command.cmd, pcmd + sizeof segcmd,
                                       (load_command.cmdsize - sizeof segcmd),
                                       segcmd.nsects, error_callback, data,
                                       &dwarf_sections, &dwarf_views)) {
            goto fail;
          }
          have_dwarf = 1;
        }
      } break;

      case MACH_O_LC_SYMTAB:
        if (!skip_symtab) {
          struct macho_symtab_command symcmd;

          memcpy(&symcmd, pcmd, sizeof symcmd);
          if (!macho_add_symtab(state, descriptor, base_address, is_64,
                                offset + symcmd.symoff, symcmd.nsyms,
                                offset + symcmd.stroff, symcmd.strsize,
                                error_callback, data)) {
            goto fail;
          }

          *found_sym = 1;
        }
        break;

      case MACH_O_LC_UUID: {
        struct macho_uuid_command uuidcmd;

        memcpy(&uuidcmd, pcmd, sizeof uuidcmd);
        memcpy(&uuid[0], &uuidcmd.uuid[0], MACH_O_UUID_LEN);
        have_uuid = 1;
      } break;

      default:
        break;
    }

    cmdoffset += load_command.cmdsize;
  }

  // We've read all we need from the executable.  An error is reported, but
  // it doesn't concern the data, and the descriptor is closed anyway.
  stacktrail_close(descriptor, error_callback, data);
  descriptor = -1;

  stacktrail_release_view(state, &cmds_view, error_callback, data);
  cmds_view_valid = 0;

  if (match_uuid != NULL) {
    // If we don't have a UUID, or it doesn't match, just ignore
    // this file.
    if (!have_uuid || memcmp(match_uuid, &uuid[0], MACH_O_UUID_LEN) != 0) {
      macho_release_dwarf_views(state, &dwarf_views, error_callback, data);
      return 1;
    }
  }

  if (have_dwarf) {
    int is_big_endian;

    is_big_endian = 0;
#if LIBSTACKTRAIL_IS(ORDER_BIG)
    is_big_endian = 1;
#endif

    if (!stacktrail_dwarf_add(state, base_address, &dwarf_sections,
                              is_big_endian, NULL, error_callback, data,
                              fileline_fn, NULL)) {
      goto fail;
    }
  }

  // A damaged dSYM file is reported, but this file is still of use.
  if (!have_dwarf && have_uuid) {
    (void)macho_add_dsym(state, filename, base_address, &uuid[0],
                         error_callback, data, fileline_fn);
  }

  return 1;

fail:
  macho_release_dwarf_views(state, &dwarf_views, error_callback, data);
  if (cmds_view_valid) {
    stacktrail_release_view(state, &cmds_view, error_callback, data);
  }
  if (descriptor != -1) {
    stacktrail_close(descriptor, error_callback, data);
  }
  return 0;
}

#ifdef HAVE_MACH_O_DYLD_H

// Record the image NAME for stacktrail_module.  HEADER is in memory, SLIDE is
// the distance of the image from the addresses in its file.

static void macho_add_segments(struct stacktrail_state *state, const char *name,
                               const struct mach_header *header,
                               uintptr_t slide,
                               stacktrail_error_callback error_callback,
                               void *data) {
  const char *filename;
  const unsigned char *command;
  uint32_t i;

  filename = stacktrail_module_name(state, name, error_callback, data);
  if (filename == NULL) {
    return;
  }

  // The header with 64 bits has one more member.
  command = (const unsigned char *)(header + 1);
  if (header->magic == MACH_O_MH_MAGIC_64) {
    command += sizeof(uint32_t);
  }
  for (i = 0; i < header->ncmds; ++i) {
    struct macho_load_command load_command;
    char segname[MACH_O_NAMELEN];
    uintptr_t address;
    uintptr_t size;
    uint32_t initprot;

    memcpy(&load_command, command, sizeof load_command);
    if (load_command.cmd == MACH_O_LC_SEGMENT_64) {
      struct macho_segment_64_command segment;

      memcpy(&segment, command, sizeof segment);
      memcpy(segname, segment.segname, sizeof segname);
      address = (uintptr_t)segment.vmaddr;
      size = (uintptr_t)segment.vmsize;
      initprot = segment.initprot;
    } else if (load_command.cmd == MACH_O_LC_SEGMENT) {
      struct macho_segment_command segment;

      memcpy(&segment, command, sizeof segment);
      memcpy(segname, segment.segname, sizeof segname);
      address = segment.vmaddr;
      size = segment.vmsize;
      initprot = segment.initprot;
    } else {
      command += load_command.cmdsize;
      continue;
    }
    // Nothing can be at the start of the address space, which a program
    // reserves without access.
    if (initprot != 0 &&
        strncmp(segname, MACH_O_LINKEDIT, sizeof segname) != 0) {
      (void)stacktrail_add_segment(state, filename, NULL, address + slide, size,
                                   address, error_callback, data);
    }
    command += load_command.cmdsize;
  }
}

// Add the backtrace data of the images that dyld has loaded.  FILENAME, which
// is open as DESCRIPTOR, is usually one of them.  This closes DESCRIPTOR.  The
// caller has set *FILELINE_FN and *FOUND_SYM.

static void macho_add_images(struct stacktrail_state *state,
                             const char *filename, int descriptor,
                             stacktrail_error_callback error_callback,
                             void *data, fileline *fileline_fn,
                             int *found_sym) {
  uint32_t c;
  uint32_t i;
  int closed_descriptor;

  closed_descriptor = 0;

  // The calls of dyld are separate, so an index means another image if one is
  // unloaded in between.  docs/usage.md asks the program not to do that.
  c = _dyld_image_count();
  for (i = 0; i < c; ++i) {
    struct stacktrail_base_address base_address;
    const struct mach_header *header;
    uint32_t cpusubtype;
    const uint32_t *match_subtype;
    const char *name;
    int d;
    fileline mff;
    int mfs;

    name = _dyld_get_image_name(i);
    if (name == NULL) {
      continue;
    }

    // The system libraries have no file, but they are modules, too.
    memset(&base_address, 0, sizeof base_address);
    base_address.m = _dyld_get_image_vmaddr_slide(i);
    header = _dyld_get_image_header(i);
    if (header != NULL) {
      macho_add_segments(state, name, header, base_address.m, error_callback,
                         data);
    }

    if (strcmp(name, filename) == 0 && !closed_descriptor) {
      d = descriptor;
      closed_descriptor = 1;
    } else {
      int does_not_exist;

      d = stacktrail_open(name, error_callback, data, &does_not_exist);
      if (d < 0) {
        continue;
      }
    }

    // The header in memory tells which part of a fat file dyld has chosen.
    match_subtype = NULL;
    if (header != NULL) {
      cpusubtype = (uint32_t)header->cpusubtype;
      match_subtype = &cpusubtype;
    }

    // The symbols are in the list even if a later step fails.
    mff = macho_nodebug;
    (void)macho_add(state, name, d, 0, NULL, match_subtype, base_address, 0,
                    error_callback, data, &mff, &mfs);
    if (mff != macho_nodebug) {
      *fileline_fn = mff;
    }
    if (mfs) {
      *found_sym = 1;
    }
  }

  if (!closed_descriptor) {
    stacktrail_close(descriptor, error_callback, data);
  }
}

#endif  // defined (HAVE_MACH_O_DYLD_H)

// The images that are loaded later are not read.

void stacktrail_update_modules(struct stacktrail_state *state ATTRIBUTE_UNUSED,
                               uintptr_t addr ATTRIBUTE_UNUSED) {}

// Initialize the backtrace data we need from a Mach-O executable.
// This closes descriptor.

int stacktrail_initialize(struct stacktrail_state *state, const char *filename,
                          int descriptor,
                          stacktrail_error_callback error_callback, void *data,
                          fileline *fileline_fn) {
  fileline macho_fileline_fn = macho_nodebug;
  int found_sym = 0;
  int use_dyld = 0;

#ifdef HAVE_MACH_O_DYLD_H
  if (!state->file_only) {
    use_dyld = 1;
    macho_add_images(state, filename, descriptor, error_callback, data,
                     &macho_fileline_fn, &found_sym);
  }
#endif

  if (!use_dyld) {
    struct stacktrail_base_address zero_base_address;

    memset(&zero_base_address, 0, sizeof zero_base_address);
    // The symbols are in the list even if a later step fails.
    if (!macho_add(state, filename, descriptor, 0, NULL, NULL,
                   zero_base_address, 0, error_callback, data,
                   &macho_fileline_fn, &found_sym) &&
        !found_sym) {
      return 0;
    }
  }

  *fileline_fn =
      stacktrail_publish(state, found_sym, macho_syminfo, macho_nosyms,
                         macho_fileline_fn, macho_nodebug);

  return 1;
}
