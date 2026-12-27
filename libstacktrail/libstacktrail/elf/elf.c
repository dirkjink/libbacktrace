// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Get debug data from an ELF file for backtraces.

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/elf_decompress.h>
#include <libstacktrail/private/filenames.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/private/platform_config.h>
#include <libstacktrail/stacktrail.h>

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#ifdef HAVE_DL_ITERATE_PHDR
#  ifdef HAVE_LINK_H
#    include <link.h>
#  endif
#  ifdef HAVE_SYS_LINK_H
#    include <sys/link.h>
#  endif
#endif

#ifndef S_ISLNK
#  ifndef S_IFLNK
#    define S_IFLNK 0120000
#  endif
#  ifndef S_IFMT
#    define S_IFMT 0170000
#  endif
#  define S_ISLNK(m) (((m) & S_IFMT) == S_IFLNK)
#endif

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

#ifndef HAVE_LSTAT

// Dummy version of lstat for systems that don't have it.

static int xlstat(const char *path ATTRIBUTE_UNUSED,
                  struct stat *st ATTRIBUTE_UNUSED) {
  return -1;
}

#  define lstat xlstat

#endif

#ifndef HAVE_READLINK

// Dummy version of readlink for systems that don't have it.

static ssize_t xreadlink(const char *path ATTRIBUTE_UNUSED,
                         char *buf ATTRIBUTE_UNUSED,
                         size_t bufsz ATTRIBUTE_UNUSED) {
  return -1;
}

#  define readlink xreadlink

#endif

// Whether a lookup reads a module that was loaded later.

#if defined(HAVE_DL_FIND_OBJECT) && defined(HAVE_DL_ITERATE_PHDR) && \
    !LIBSTACKTRAIL_IS(ABI_FDPIC)
#  define ELF_FOLLOWS_MODULES
#  include <dlfcn.h>
#endif

#ifndef HAVE_DL_ITERATE_PHDR

// Dummy version of dl_iterate_phdr for systems that don't have it.

#  define dl_phdr_info x_dl_phdr_info
#  define dl_iterate_phdr x_dl_iterate_phdr

struct dl_phdr_info {
  uintptr_t dlpi_addr;
  const char *dlpi_name;
};

static int dl_iterate_phdr(int (*callback)(struct dl_phdr_info *, size_t,
                                           void *) ATTRIBUTE_UNUSED,
                           void *data ATTRIBUTE_UNUSED) {
  return 0;
}

#endif  // ! defined (HAVE_DL_ITERATE_PHDR)

// The configure checks (cmake/libstacktrail-configure-checks.cmake) must tell
// us through config.h whether we are 32-bit or 64-bit
// ELF.  We could make this code test and support either possibility,
// but there is no point.  This code only works for the currently
// running executable, which means that we know the ELF mode at
// configure time.

#if STACKTRAIL_ELF_SIZE != 32 && STACKTRAIL_ELF_SIZE != 64
#  error "Unknown STACKTRAIL_ELF_SIZE"
#endif

// <link.h> might #include <elf.h> which might define our constants
// with slightly different values.  Undefine them to be safe.

#undef EI_NIDENT
#undef EI_MAG0
#undef EI_MAG1
#undef EI_MAG2
#undef EI_MAG3
#undef EI_CLASS
#undef EI_DATA
#undef EI_VERSION
#undef ELFMAG0
#undef ELFMAG1
#undef ELFMAG2
#undef ELFMAG3
#undef ELFCLASS32
#undef ELFCLASS64
#undef ELFDATA2LSB
#undef ELFDATA2MSB
#undef EV_CURRENT
#undef ET_DYN
#undef EM_PPC64
#undef EF_PPC64_ABI
#undef SHN_LORESERVE
#undef SHN_XINDEX
#undef SHN_UNDEF
#undef SHT_PROGBITS
#undef SHT_SYMTAB
#undef SHT_STRTAB
#undef SHT_DYNSYM
#undef SHF_COMPRESSED
#undef SHF_ALLOC
#undef STT_OBJECT
#undef STT_FUNC
#undef NT_GNU_BUILD_ID
#undef ELFCOMPRESS_ZLIB
#undef ELFCOMPRESS_ZSTD

// Basic types.

typedef uint16_t b_elf_half;  // Elf_Half.
typedef uint32_t b_elf_word;  // Elf_Word.
typedef int32_t b_elf_sword;  // Elf_Sword.

#if STACKTRAIL_ELF_SIZE == 32

typedef uint32_t b_elf_addr;  // Elf_Addr.
typedef uint32_t b_elf_off;   // Elf_Off.

typedef uint32_t b_elf_wxword;  // 32-bit Elf_Word, 64-bit ELF_Xword.

#else

typedef uint64_t b_elf_addr;   // Elf_Addr.
typedef uint64_t b_elf_off;    // Elf_Off.
typedef uint64_t b_elf_xword;  // Elf_Xword.
typedef int64_t b_elf_sxword;  // Elf_Sxword.

typedef uint64_t b_elf_wxword;  // 32-bit Elf_Word, 64-bit ELF_Xword.

#endif

// Data structures and associated constants.

#define EI_NIDENT 16

typedef struct {
  unsigned char e_ident[EI_NIDENT];  // ELF "magic number"
  b_elf_half e_type;                 // Identifies object file type
  b_elf_half e_machine;              // Specifies required architecture
  b_elf_word e_version;              // Identifies object file version
  b_elf_addr e_entry;                // Entry point virtual address
  b_elf_off e_phoff;                 // Program header table file offset
  b_elf_off e_shoff;                 // Section header table file offset
  b_elf_word e_flags;                // Processor-specific flags
  b_elf_half e_ehsize;               // ELF header size in bytes
  b_elf_half e_phentsize;            // Program header table entry size
  b_elf_half e_phnum;                // Program header table entry count
  b_elf_half e_shentsize;            // Section header table entry size
  b_elf_half e_shnum;                // Section header table entry count
  b_elf_half e_shstrndx;             // Section header string table index
} b_elf_ehdr;                        // Elf_Ehdr.

#define EI_MAG0 0
#define EI_MAG1 1
#define EI_MAG2 2
#define EI_MAG3 3
#define EI_CLASS 4
#define EI_DATA 5
#define EI_VERSION 6

#define ELFMAG0 0x7f
#define ELFMAG1 'E'
#define ELFMAG2 'L'
#define ELFMAG3 'F'

#define ELFCLASS32 1
#define ELFCLASS64 2

#define ELFDATA2LSB 1
#define ELFDATA2MSB 2

#define EV_CURRENT 1

#define ET_DYN 3

#define EM_PPC64 21
#define EF_PPC64_ABI 3

typedef struct {
  b_elf_word sh_name;                  // Section name, index in string tbl
  b_elf_word sh_type;                  // Type of section
  b_elf_wxword sh_flags;               // Miscellaneous section attributes
  b_elf_addr sh_addr;                  // Section virtual addr at execution
  b_elf_off sh_offset;                 // Section file offset
  b_elf_wxword sh_size;                // Size of section in bytes
  b_elf_word sh_link;                  // Index of another section
  b_elf_word sh_info;                  // Additional section information
  b_elf_wxword sh_addralign;           // Section alignment
  b_elf_wxword sh_entsize;             // Entry size if section holds table
} __attribute__((packed)) b_elf_shdr;  // Elf_Shdr.

#define SHN_UNDEF 0x0000      // Undefined section
#define SHN_LORESERVE 0xFF00  // Begin range of reserved indices
#define SHN_XINDEX 0xFFFF     // Section index is held elsewhere

#define SHT_PROGBITS 1
#define SHT_SYMTAB 2
#define SHT_STRTAB 3
#define SHT_DYNSYM 11

#define SHF_ALLOC 0x2
#define SHF_COMPRESSED 0x800

#if STACKTRAIL_ELF_SIZE == 32

typedef struct {
  b_elf_word st_name;                 // Symbol name, index in string tbl
  b_elf_addr st_value;                // Symbol value
  b_elf_word st_size;                 // Symbol size
  unsigned char st_info;              // Symbol binding and type
  unsigned char st_other;             // Visibility and other data
  b_elf_half st_shndx;                // Symbol section index
} __attribute__((packed)) b_elf_sym;  // Elf_Sym.

#else  // STACKTRAIL_ELF_SIZE != 32

typedef struct {
  b_elf_word st_name;                 // Symbol name, index in string tbl
  unsigned char st_info;              // Symbol binding and type
  unsigned char st_other;             // Visibility and other data
  b_elf_half st_shndx;                // Symbol section index
  b_elf_addr st_value;                // Symbol value
  b_elf_xword st_size;                // Symbol size
} __attribute__((packed)) b_elf_sym;  // Elf_Sym.

#endif  // STACKTRAIL_ELF_SIZE != 32

#define STT_OBJECT 1
#define STT_FUNC 2

typedef struct {
  uint32_t namesz;
  uint32_t descsz;
  uint32_t type;
  char name[];
} __attribute__((packed)) b_elf_note;

#define NT_GNU_BUILD_ID 3

#if STACKTRAIL_ELF_SIZE == 32

typedef struct {
  b_elf_word ch_type;       // Compression algorithm
  b_elf_word ch_size;       // Uncompressed size
  b_elf_word ch_addralign;  // Alignment for uncompressed data
} b_elf_chdr;               // Elf_Chdr

#else  // STACKTRAIL_ELF_SIZE != 32

typedef struct {
  b_elf_word ch_type;        // Compression algorithm
  b_elf_word ch_reserved;    // Reserved
  b_elf_xword ch_size;       // Uncompressed size
  b_elf_xword ch_addralign;  // Alignment for uncompressed data
} b_elf_chdr;                // Elf_Chdr

#endif  // STACKTRAIL_ELF_SIZE != 32

#define ELFCOMPRESS_ZLIB 1
#define ELFCOMPRESS_ZSTD 2

// Names of sections, indexed by enum dwarf_section in internal.h.

static const char *const dwarf_section_names[DEBUG_MAX] = {
    ".debug_info",        ".debug_line",     ".debug_abbrev",
    ".debug_ranges",      ".debug_str",      ".debug_addr",
    ".debug_str_offsets", ".debug_line_str", ".debug_rnglists"};

// Information we gather for the sections we care about.

struct debug_section_info {
  // Section file offset.
  off_t offset;
  // Section size.
  size_t size;
  // Section contents, after read from file.
  const unsigned char *data;
  // Whether the SHF_COMPRESSED flag is set for the section.
  int compressed;
  // Whether DATA is memory of its own, with the uncompressed contents.
  int allocated;
};

// Information we keep for an ELF symbol.

struct elf_symbol {
  // The name of the symbol.
  const char *name;
  // The address of the symbol.
  uintptr_t address;
  // The size of the symbol.
  size_t size;
  // The highest end of this symbol and of all symbols before it.
  uintptr_t max_end;
};

// Information to pass to elf_syminfo.

struct elf_syminfo_data {
  // The link to the symbols of the next module.
  struct stacktrail_list_entry link;
  // The ELF symbols, sorted by address.
  struct elf_symbol *symbols;
  // The number of symbols.
  size_t count;
  // See struct stacktrail_base_address.
  const int *unloaded;
};

// A view that works for either a file or memory.

struct elf_view {
  struct stacktrail_view view;
  int release;  // If non-zero, must call stacktrail_release_view.
};

// Information about PowerPC64 ELFv1 .opd section.

struct elf_ppc64_opd_data {
  // Address of the .opd section.
  b_elf_addr addr;
  // Section data.
  const char *data;
  // Size of the .opd section.
  size_t size;
  // Corresponding section view.
  struct elf_view view;
};

// What an ELF file is read for.

enum elf_role {
  // The program, at the first attempt.
  ELF_ROLE_PROGRAM,
  // A module at a known address, or the file in its .gnu_debugdata section.
  ELF_ROLE_MODULE,
  // A separate debug file.  No further debug file is searched for then, except
  // the common one that its .gnu_debugaltlink section names.
  ELF_ROLE_DEBUG,
  // A common debug file, which other debug files refer to.
  ELF_ROLE_COMMON_DEBUG
};

// An ELF file to read.

struct elf_source {
  enum elf_role role;
  // Where the search for separate debug files starts.
  const char *filename;
  // The open file, or, if this is -1, the MEMORY_SIZE bytes at MEMORY.
  int descriptor;
  const unsigned char *memory;
  size_t memory_size;
  // The .opd section of the file that this one belongs to, for a file without
  // its own, or NULL.
  const struct elf_ppc64_opd_data *opd;
  // If BUILDID_SIZE is not 0, the file must have this build ID.
  const char *buildid_data;
  uint32_t buildid_size;
};

// What was found in an ELF file, and in the files that it leads to.

struct elf_result {
  // Whether symbols were added.
  int found_sym;
  // Whether debug info was added; a common debug file alone does not count.
  int found_dwarf;
  // The function for lines, if FOUND_DWARF.
  fileline fileline_fn;
  // The debug info of this file, if FOUND_DWARF.
  struct dwarf_data *dwarf;
};

// Add what was found in another file to RESULT.

static void elf_merge_result(struct elf_result *result,
                             const struct elf_result *other) {
  result->found_sym |= other->found_sym;
  if (other->found_dwarf) {
    result->found_dwarf = 1;
    result->fileline_fn = other->fileline_fn;
  }
}

// Create a view of SIZE bytes of SOURCE at OFFSET.

static int elf_get_view(struct stacktrail_state *state,
                        const struct elf_source *source, off_t offset,
                        uint64_t size, stacktrail_error_callback error_callback,
                        void *data, struct elf_view *view) {
  if (source->descriptor >= 0) {
    view->release = 1;
    return stacktrail_get_view(state, source->descriptor, offset, size,
                               error_callback, data, &view->view);
  }
  if (size > source->memory_size ||
      (uint64_t)offset > source->memory_size - size) {
    error_callback(data, "out of range for in-memory file", 0);
    return 0;
  }
  view->view.data = (const void *)(source->memory + offset);
  view->view.base = NULL;
  view->view.len = size;
  view->release = 0;
  return 1;
}

// Release a view read by elf_get_view.

static void elf_release_view(struct stacktrail_state *state,
                             struct elf_view *view,
                             stacktrail_error_callback error_callback,
                             void *data) {
  if (view->release) {
    stacktrail_release_view(state, &view->view, error_callback, data);
  }
}

// Return the CRC-32 of the entire file open at DESCRIPTOR.

static uint32_t elf_crc32_file(struct stacktrail_state *state, int descriptor,
                               stacktrail_error_callback error_callback,
                               void *data) {
  struct stat st;
  struct stacktrail_view file_view;
  uint32_t ret;

  if (fstat(descriptor, &st) < 0) {
    error_callback(data, "fstat", errno);
    return 0;
  }

  if (!stacktrail_get_view(state, descriptor, 0, (uint64_t)st.st_size,
                           error_callback, data, &file_view)) {
    return 0;
  }

  ret = stacktrail_crc32(0, (const unsigned char *)file_view.data,
                         (size_t)st.st_size);

  stacktrail_release_view(state, &file_view, error_callback, data);

  return ret;
}

static int elf_syminfo(struct stacktrail_state *state, uintptr_t addr,
                       stacktrail_syminfo_callback callback,
                       stacktrail_error_callback error_callback, void *data);

// A dummy callback function used when we can't find a symbol
// table.

static int elf_nosyms(struct stacktrail_state *state, uintptr_t addr,
                      stacktrail_syminfo_callback callback,
                      stacktrail_error_callback error_callback, void *data) {
  // A module that was loaded later may be the first one with symbols.
  stacktrail_update_modules(state, addr);
  if (stacktrail_list_load(state, &state->syminfo_data) != NULL) {
    return elf_syminfo(state, addr, callback, error_callback, data);
  }
  error_callback(data, "no symbol table in ELF executable", -1);
  return 0;
}

// A callback function used when we can't find any debug info.

static int elf_nodebug(struct stacktrail_state *state, uintptr_t pc,
                       stacktrail_full_callback callback,
                       stacktrail_error_callback error_callback, void *data) {
  return stacktrail_symbol_fileline(
      state, pc, elf_nosyms,
      "no debug info in ELF executable (make sure to compile with -g)",
      callback, error_callback, data);
}

// Compare struct elf_symbol for qsort: by address, and the larger one of two
// symbols at the same address first, as the outer one.

static int elf_symbol_compare(const void *v1, const void *v2) {
  const struct elf_symbol *e1 = (const struct elf_symbol *)v1;
  const struct elf_symbol *e2 = (const struct elf_symbol *)v2;

  if (e1->address < e2->address) {
    return -1;
  }
  if (e1->address > e2->address) {
    return 1;
  }
  if (e1->size > e2->size) {
    return -1;
  }
  if (e1->size < e2->size) {
    return 1;
  }
  return 0;
}

// Return the innermost symbol in the COUNT sorted SYMBOLS that contains ADDR,
// or NULL.  Symbols can have the same address or be inside each other, so
// that bsearch could miss the one that contains ADDR.

static const struct elf_symbol *elf_find_symbol(
    const struct elf_symbol *symbols, size_t count, uintptr_t addr) {
  size_t low = 0;
  size_t high = count;

  // Find the first symbol behind ADDR.
  while (low < high) {
    const size_t mid = low + ((high - low) / 2);

    if (symbols[mid].address <= addr) {
      low = mid + 1;
    } else {
      high = mid;
    }
  }

  // Go back until no symbol can contain ADDR any more.
  while (low > 0 && symbols[low - 1].max_end > addr) {
    --low;
    if (addr - symbols[low].address < symbols[low].size) {
      return &symbols[low];
    }
  }
  return NULL;
}

// Return non-zero if SYM should be included in the syminfo symbol
// table: a function or object defined in an allocated section.
// Symbols from non-allocated sections (e.g. LLVM coverage records in
// __llvm_covfun) have an st_value that is an offset within the
// section rather than a runtime address, and would shadow real
// symbols in stacktrail_syminfo().  Special st_shndx values such as
// SHN_ABS and SHN_COMMON (st_shndx >= shnum) are dropped as well:
// absolute linker labels have no size, and the rest have no runtime
// address at all, so neither can bound a lookup.  SHN_XINDEX (0xffff)
// is preserved so symbols in binaries with >= 65,280 sections remain
// available.
//
// Note that SHDRS has no entry for section index zero: elf_add reads
// the section headers skipping the first (NULL) one, so ELF section
// N lives at SHDRS[N-1] and the st_shndx >= shnum check below is
// what keeps that index in bounds.

static int elf_is_syminfo_symbol(const b_elf_sym *sym, const b_elf_shdr *shdrs,
                                 unsigned int shnum) {
  int info = sym->st_info & 0xf;

  if (info != STT_FUNC && info != STT_OBJECT) {
    return 0;
  }
  if (sym->st_shndx == SHN_UNDEF) {
    return 0;
  }
  if (sym->st_shndx == SHN_XINDEX) {
    return 1;
  }
  if (sym->st_shndx >= shnum) {
    return 0;
  }
  return (shdrs[sym->st_shndx - 1].sh_flags & SHF_ALLOC) != 0;
}

// Initialize the symbol table info for elf_syminfo.

static int elf_initialize_syminfo(
    struct stacktrail_state *state, struct stacktrail_base_address base_address,
    const unsigned char *symtab_data, size_t symtab_size,
    const unsigned char *strtab, size_t strtab_size, const b_elf_shdr *shdrs,
    unsigned int shnum, stacktrail_error_callback error_callback, void *data,
    struct elf_syminfo_data *sdata, const struct elf_ppc64_opd_data *opd) {
  size_t sym_count;
  const b_elf_sym *sym;
  size_t elf_symbol_count;
  size_t elf_symbol_size;
  struct elf_symbol *elf_symbols;
  size_t i;
  unsigned int j;

  sym_count = symtab_size / sizeof(b_elf_sym);

  // We only care about the symbols of functions and objects.  Count them.
  sym = (const b_elf_sym *)symtab_data;
  elf_symbol_count = 0;
  for (i = 0; i < sym_count; ++i, ++sym) {
    if (elf_is_syminfo_symbol(sym, shdrs, shnum)) {
      ++elf_symbol_count;
    }
  }

  // A table without such symbols is no error, but an allocation of 0 bytes can
  // be one.
  elf_symbol_size = (elf_symbol_count == 0 ? 1 : elf_symbol_count) *
                    sizeof(struct elf_symbol);
  elf_symbols = ((struct elf_symbol *)stacktrail_alloc(state, elf_symbol_size,
                                                       error_callback, data));
  if (elf_symbols == NULL) {
    return 0;
  }

  sym = (const b_elf_sym *)symtab_data;
  j = 0;
  for (i = 0; i < sym_count; ++i, ++sym) {
    if (!elf_is_syminfo_symbol(sym, shdrs, shnum)) {
      continue;
    }
    // The array was allocated for elf_symbol_count entries computed
    // by the same predicate above; guard against a mismatch between
    // the two passes to avoid overflowing the allocation.
    if (j >= elf_symbol_count) {
      error_callback(data, "internal error: symbol count mismatch", 0);
      stacktrail_free(state, elf_symbols, elf_symbol_size, error_callback,
                      data);
      return 0;
    }
    if (sym->st_name >= strtab_size) {
      error_callback(data, "symbol string index out of range", 0);
      stacktrail_free(state, elf_symbols, elf_symbol_size, error_callback,
                      data);
      return 0;
    }
    elf_symbols[j].name = (const char *)strtab + sym->st_name;
    // Special case PowerPC64 ELFv1 symbols in .opd section, if the symbol
    // is a function descriptor, read the actual code address from the
    // descriptor.
    if (opd && sym->st_value >= opd->addr && opd->size >= sizeof(b_elf_addr) &&
        sym->st_value - opd->addr <= opd->size - sizeof(b_elf_addr)) {
      b_elf_addr code_address;

      memcpy(&code_address, opd->data + (sym->st_value - opd->addr),
             sizeof code_address);
      elf_symbols[j].address = code_address;
    } else {
      elf_symbols[j].address = sym->st_value;
    }
    elf_symbols[j].address =
        stacktrail_add_base(elf_symbols[j].address, base_address);
    elf_symbols[j].size = sym->st_size;
    ++j;
  }

  stacktrail_qsort(elf_symbols, elf_symbol_count, sizeof(struct elf_symbol),
                   elf_symbol_compare);
  for (i = 0; i < elf_symbol_count; ++i) {
    uintptr_t end = elf_symbols[i].address + elf_symbols[i].size;

    if (end < elf_symbols[i].address) {
      end = UINTPTR_MAX;
    }
    if (i > 0 && end < elf_symbols[i - 1].max_end) {
      end = elf_symbols[i - 1].max_end;
    }
    elf_symbols[i].max_end = end;
  }

  sdata->symbols = elf_symbols;
  sdata->count = elf_symbol_count;
  sdata->unloaded = base_address.unloaded;

  return 1;
}

// Return the symbol name and value for an ADDR.

static int elf_syminfo(
    struct stacktrail_state *state, uintptr_t addr,
    stacktrail_syminfo_callback callback,
    stacktrail_error_callback error_callback ATTRIBUTE_UNUSED, void *data) {
  struct stacktrail_list_entry *entry;
  const struct elf_symbol *sym = NULL;

  stacktrail_update_modules(state, addr);

  for (entry = stacktrail_list_load(state, &state->syminfo_data); entry != NULL;
       entry = stacktrail_list_load(state, &entry->next)) {
    const struct elf_syminfo_data *edata =
        (const struct elf_syminfo_data *)entry;

    if (stacktrail_is_unloaded(edata->unloaded)) {
      continue;
    }
    sym = elf_find_symbol(edata->symbols, edata->count, addr);
    if (sym != NULL) {
      break;
    }
  }

  if (sym == NULL) {
    stacktrail_report_symbol(state, callback, data, addr, NULL, 0, 0);
  } else {
    stacktrail_report_symbol(state, callback, data, addr, sym->name,
                             sym->address, sym->size);
  }
  return 1;
}

// Return whether FILENAME is a symlink.

static int elf_is_symlink(const char *filename) {
  struct stat st;

  if (lstat(filename, &st) < 0) {
    return 0;
  }
  return S_ISLNK(st.st_mode);
}

// Return the results of reading the symlink FILENAME in a buffer
// allocated by stacktrail_alloc.  Return the length of the buffer in
// *PLEN.

static char *elf_readlink(struct stacktrail_state *state, const char *filename,
                          stacktrail_error_callback error_callback, void *data,
                          size_t *plen) {
  size_t len;
  char *buf;

  len = 128;
  while (1) {
    ssize_t rl;

    buf = stacktrail_alloc(state, len, error_callback, data);
    if (buf == NULL) {
      return NULL;
    }
    rl = readlink(filename, buf, len);
    if (rl < 0) {
      stacktrail_free(state, buf, len, error_callback, data);
      return NULL;
    }
    if ((size_t)rl < len - 1) {
      buf[rl] = '\0';
      *plen = len;
      return buf;
    }
    stacktrail_free(state, buf, len, error_callback, data);
    len *= 2;
  }
}

// The tests use a directory of their own.

#ifndef SYSTEM_BUILD_ID_DIR
#  define SYSTEM_BUILD_ID_DIR "/usr/lib/debug/.build-id/"
#endif

// A separate debug file that has been found.

struct elf_debugfile {
  // Its open file descriptor.
  int descriptor;
  // Its name, which a reference in the file is relative to.  It is
  // allocated by stacktrail_alloc.
  char *filename;
  size_t filename_size;
};

// Open a separate debug info file, using the build ID to find it.
// Returns 1 and sets *DEBUGFILE if there is one, or returns 0.
//
// The GDB manual says that the only place gdb looks for a debug file
// when the build ID is known is in /usr/lib/debug/.build-id.

static int elf_open_debugfile_by_buildid(
    struct stacktrail_state *state, const char *buildid_data,
    size_t buildid_size, stacktrail_error_callback error_callback, void *data,
    struct elf_debugfile *debugfile) {
  const char *const prefix = SYSTEM_BUILD_ID_DIR;
  const size_t prefix_len = strlen(prefix);
  const char *const suffix = ".debug";
  const size_t suffix_len = strlen(suffix);
  size_t len;
  char *bd_filename;
  char *t;
  size_t i;
  int ret;
  int does_not_exist;

  len = prefix_len + buildid_size * 2 + suffix_len + 2;
  bd_filename = stacktrail_alloc(state, len, error_callback, data);
  if (bd_filename == NULL) {
    return 0;
  }

  t = bd_filename;
  memcpy(t, prefix, prefix_len);
  t += prefix_len;
  for (i = 0; i < buildid_size; i++) {
    unsigned char b;
    unsigned char nib;

    b = (unsigned char)buildid_data[i];
    nib = (unsigned char)((b & 0xf0) >> 4);
    *t++ = (char)(nib < 10 ? '0' + nib : 'a' + nib - 10);
    nib = b & 0x0f;
    *t++ = (char)(nib < 10 ? '0' + nib : 'a' + nib - 10);
    if (i == 0) {
      *t++ = '/';
    }
  }
  memcpy(t, suffix, suffix_len);
  t[suffix_len] = '\0';

  ret = stacktrail_open(bd_filename, error_callback, data, &does_not_exist);

  if (ret < 0) {
    stacktrail_free(state, bd_filename, len, error_callback, data);
    return 0;
  }

  // gdb checks that the debuginfo file has the same build ID note.
  // That seems kind of pointless to me--why would it have the right
  // name but not the right build ID?--so skipping the check.

  debugfile->descriptor = ret;
  debugfile->filename = bd_filename;
  debugfile->filename_size = len;
  return 1;
}

// Try to open a file whose name is PREFIX (length PREFIX_LEN)
// concatenated with PREFIX2 (length PREFIX2_LEN) concatenated with
// DEBUGLINK_NAME.  REF_FILENAME is the file that contains the
// debuglink; it is never opened as its own debug file.  If DEBUGLINK_CRC
// is not 0, a file with another checksum does not count.  Returns 1 and
// sets *DEBUGFILE if the file is there, or returns 0.

static int elf_try_debugfile(struct stacktrail_state *state, const char *prefix,
                             size_t prefix_len, const char *prefix2,
                             size_t prefix2_len, const char *debuglink_name,
                             uint32_t debuglink_crc, const char *ref_filename,
                             stacktrail_error_callback error_callback,
                             void *data, struct elf_debugfile *debugfile) {
  size_t debuglink_len;
  size_t try_len;
  char *try;
  int does_not_exist;
  int ret;

  debuglink_len = strlen(debuglink_name);
  try_len = prefix_len + prefix2_len + debuglink_len + 1;
  try = stacktrail_alloc(state, try_len, error_callback, data);
  if (try == NULL) {
    return 0;
  }

  memcpy(try, prefix, prefix_len);
  memcpy(try + prefix_len, prefix2, prefix2_len);
  memcpy(try + prefix_len + prefix2_len, debuglink_name, debuglink_len);
  try[prefix_len + prefix2_len + debuglink_len] = '\0';

  // The debuglink name can be the name of the file that contains it;
  // don't take that file for its own debug file.
  if (ref_filename != NULL && strcmp(try, ref_filename) == 0) {
    stacktrail_free(state, try, try_len, error_callback, data);
    return 0;
  }

  ret = stacktrail_open(try, error_callback, data, &does_not_exist);

  if (ret >= 0 && debuglink_crc != 0 &&
      elf_crc32_file(state, ret, error_callback, data) != debuglink_crc) {
    stacktrail_close(ret, error_callback, data);
    ret = -1;
  }
  if (ret < 0) {
    stacktrail_free(state, try, try_len, error_callback, data);
    return 0;
  }

  debugfile->descriptor = ret;
  debugfile->filename = try;
  debugfile->filename_size = try_len;
  return 1;
}

// Open a separate debug info file, using the debuglink section data
// to find it.  Returns 1 and sets *DEBUGFILE if there is one, or returns 0.

static int elf_open_debugfile_by_debuglink(
    struct stacktrail_state *state, const char *filename,
    const char *debuglink_name, uint32_t debuglink_crc,
    stacktrail_error_callback error_callback, void *data,
    struct elf_debugfile *debugfile) {
  int ret = 0;
  char *alc;
  size_t alc_len;
  const char *slash;
  const char *prefix;
  size_t prefix_len;

  // Resolve symlinks in FILENAME.  Since FILENAME is fairly likely to
  // be /proc/self/exe, symlinks are common.  We don't try to resolve
  // the whole path name, just the base name.
  alc = NULL;
  alc_len = 0;
  while (elf_is_symlink(filename)) {
    char *new_buf;
    size_t new_len;

    new_buf = elf_readlink(state, filename, error_callback, data, &new_len);
    if (new_buf == NULL) {
      break;
    }

    if (new_buf[0] == '/') {
      filename = new_buf;
    } else {
      slash = strrchr(filename, '/');
      if (slash == NULL) {
        filename = new_buf;
      } else {
        size_t clen;
        char *c;

        slash++;
        clen = (size_t)(slash - filename) + strlen(new_buf) + 1;
        c = stacktrail_alloc(state, clen, error_callback, data);
        if (c == NULL) {
          stacktrail_free(state, new_buf, new_len, error_callback, data);
          goto done;
        }

        memcpy(c, filename, (size_t)(slash - filename));
        memcpy(c + (slash - filename), new_buf, strlen(new_buf));
        c[(size_t)(slash - filename) + strlen(new_buf)] = '\0';
        stacktrail_free(state, new_buf, new_len, error_callback, data);
        filename = c;
        new_buf = c;
        new_len = clen;
      }
    }

    if (alc != NULL) {
      stacktrail_free(state, alc, alc_len, error_callback, data);
    }
    alc = new_buf;
    alc_len = new_len;
  }

  // An absolute name needs no directory.

  if (debuglink_name[0] == '/' &&
      elf_try_debugfile(state, "", 0, "", 0, debuglink_name, debuglink_crc,
                        filename, error_callback, data, debugfile)) {
    ret = 1;
    goto done;
  }

  // Look for DEBUGLINK_NAME in the same directory as FILENAME, in a .debug
  // subdirectory of it, and in /usr/lib/debug.

  slash = strrchr(filename, '/');
  if (slash == NULL) {
    prefix = "";
    prefix_len = 0;
  } else {
    slash++;
    prefix = filename;
    prefix_len = (size_t)(slash - filename);
  }

  ret = elf_try_debugfile(state, prefix, prefix_len, "", 0, debuglink_name,
                          debuglink_crc, filename, error_callback, data,
                          debugfile) ||
        elf_try_debugfile(state, prefix, prefix_len, ".debug/",
                          strlen(".debug/"), debuglink_name, debuglink_crc,
                          filename, error_callback, data, debugfile) ||
        elf_try_debugfile(state, "/usr/lib/debug/", strlen("/usr/lib/debug/"),
                          prefix, prefix_len, debuglink_name, debuglink_crc,
                          filename, error_callback, data, debugfile);

done:
  if (alc != NULL && alc_len > 0) {
    stacktrail_free(state, alc, alc_len, error_callback, data);
  }
  return ret;
}

// What elf_scan_sections finds in a file.  Each view is there if its member
// *_valid is non-zero, and the names and data behind it point into it.

struct elf_scan {
  // The build ID.
  const char *buildid_data;
  // The name of a separate debug file.
  const char *debuglink_name;
  // The name and the build ID of a common debug file.
  const char *debugaltlink_name;
  const char *debugaltlink_buildid_data;
  // The size of a compressed file with more symbols.
  size_t gnu_debugdata_size;
  // The views of these four sections.
  struct elf_view buildid_view;
  struct elf_view debuglink_view;
  struct elf_view debugaltlink_view;
  struct elf_view gnu_debugdata_view;
  // The function descriptors of PowerPC64 ELFv1.
  struct elf_ppc64_opd_data opd;
  // The debug sections, and those with the old names of compressed ones.
  struct debug_section_info sections[DEBUG_MAX];
  struct debug_section_info zsections[DEBUG_MAX];
  // The indexes of the symbol tables, or 0.
  unsigned int symtab_shndx;
  unsigned int dynsym_shndx;
  uint32_t buildid_size;
  uint32_t debuglink_crc;
  uint32_t debugaltlink_buildid_size;
  int buildid_view_valid;
  int debuglink_view_valid;
  int debugaltlink_view_valid;
  int gnu_debugdata_view_valid;
  int opd_view_valid;
};

// Release the views that are left in SCAN.

static void elf_release_scan(struct stacktrail_state *state,
                             struct elf_scan *scan,
                             stacktrail_error_callback error_callback,
                             void *data) {
  if (scan->debuglink_view_valid) {
    elf_release_view(state, &scan->debuglink_view, error_callback, data);
    scan->debuglink_view_valid = 0;
  }
  if (scan->debugaltlink_view_valid) {
    elf_release_view(state, &scan->debugaltlink_view, error_callback, data);
    scan->debugaltlink_view_valid = 0;
  }
  if (scan->gnu_debugdata_view_valid) {
    elf_release_view(state, &scan->gnu_debugdata_view, error_callback, data);
    scan->gnu_debugdata_view_valid = 0;
  }
  if (scan->buildid_view_valid) {
    elf_release_view(state, &scan->buildid_view, error_callback, data);
    scan->buildid_view_valid = 0;
  }
  if (scan->opd_view_valid) {
    elf_release_view(state, &scan->opd.view, error_callback, data);
    scan->opd_view_valid = 0;
  }
}

// Look in the section headers SHDRS of a file for the symbol table and the
// debug sections, and read the sections that lead to other files or that the
// symbols need.  The other parameters are those of elf_add, and what it has
// read: the header EHDR, and SHSTR_SIZE bytes of section names in NAMES.  SCAN
// must be all zero.  Returns 1 on success.  Returns 0 on an error, and if the
// file does not have the build ID of SOURCE.  In both cases the caller
// must call elf_release_scan.

static int elf_scan_sections(struct stacktrail_state *state,
                             const struct elf_source *source,
                             const b_elf_ehdr *ehdr, const b_elf_shdr *shdrs,
                             unsigned int shnum, const char *names,
                             size_t shstr_size,
                             stacktrail_error_callback error_callback,
                             void *data, struct elf_scan *scan) {
  const int is_debug =
      source->role == ELF_ROLE_DEBUG || source->role == ELF_ROLE_COMMON_DEBUG;
  unsigned int i;

  for (i = 1; i < shnum; ++i) {
    const b_elf_shdr *shdr;
    unsigned int sh_name;
    const char *name;
    int j;

    shdr = &shdrs[i - 1];

    if (shdr->sh_type == SHT_SYMTAB) {
      scan->symtab_shndx = i;
    } else if (shdr->sh_type == SHT_DYNSYM) {
      scan->dynsym_shndx = i;
    }

    sh_name = shdr->sh_name;
    if (sh_name >= shstr_size) {
      error_callback(data, "ELF section name out of range", 0);
      return 0;
    }

    name = names + sh_name;

    for (j = 0; j < (int)DEBUG_MAX; ++j) {
      if (strcmp(name, dwarf_section_names[j]) == 0) {
        if (shdr->sh_size != 0 &&
            !stacktrail_is_file_range(shdr->sh_offset, shdr->sh_size)) {
          error_callback(data, "ELF debug section out of range", 0);
          return 0;
        }
        scan->sections[j].offset = (off_t)shdr->sh_offset;
        scan->sections[j].size = shdr->sh_size;
        scan->sections[j].compressed = (shdr->sh_flags & SHF_COMPRESSED) != 0;
        break;
      }
    }

    if (name[0] == '.' && name[1] == 'z') {
      for (j = 0; j < (int)DEBUG_MAX; ++j) {
        if (strcmp(name + 2, dwarf_section_names[j] + 1) == 0) {
          if (shdr->sh_size != 0 &&
              !stacktrail_is_file_range(shdr->sh_offset, shdr->sh_size)) {
            error_callback(data, "ELF debug section out of range", 0);
            return 0;
          }
          scan->zsections[j].offset = (off_t)shdr->sh_offset;
          scan->zsections[j].size = shdr->sh_size;
          break;
        }
      }
    }

    // Read the build ID if present.  This could check for any
    // SHT_NOTE section with the right note name and type, but gdb
    // looks for a specific section name.
    if ((!is_debug || source->buildid_data != NULL) &&
        !scan->buildid_view_valid && strcmp(name, ".note.gnu.build-id") == 0) {
      const b_elf_note *note;

      if (!elf_get_view(state, source, (off_t)shdr->sh_offset, shdr->sh_size,
                        error_callback, data, &scan->buildid_view)) {
        return 0;
      }

      scan->buildid_view_valid = 1;
      note = (const b_elf_note *)scan->buildid_view.view.data;
      if (shdr->sh_size >= 12 && note->type == NT_GNU_BUILD_ID &&
          note->namesz == 4 &&
          shdr->sh_size >=
              (12 + ((note->namesz + 3) & ~3U) + (uint64_t)note->descsz) &&
          memcmp(note->name, "GNU", 4) == 0) {
        scan->buildid_data = &note->name[0] + ((note->namesz + 3) & ~3U);
        scan->buildid_size = note->descsz;
      }

      if (source->buildid_size != 0) {
        if (scan->buildid_size != source->buildid_size) {
          return 0;
        }

        if (memcmp(scan->buildid_data, source->buildid_data,
                   scan->buildid_size) != 0) {
          return 0;
        }
      }
    }

    // Read the debuglink file if present.
    if (!is_debug && !scan->debuglink_view_valid &&
        strcmp(name, ".gnu_debuglink") == 0) {
      const char *debuglink_data;
      size_t crc_offset;

      if (!elf_get_view(state, source, (off_t)shdr->sh_offset, shdr->sh_size,
                        error_callback, data, &scan->debuglink_view)) {
        return 0;
      }

      scan->debuglink_view_valid = 1;
      debuglink_data = (const char *)scan->debuglink_view.view.data;
      crc_offset = strnlen(debuglink_data, shdr->sh_size);
      // The checksum follows the terminating zero, at a multiple of four.
      crc_offset = (crc_offset + 4) & ~(size_t)3;
      if (crc_offset + 4 <= shdr->sh_size) {
        scan->debuglink_name = debuglink_data;
        memcpy(&scan->debuglink_crc, debuglink_data + crc_offset,
               sizeof scan->debuglink_crc);
      }
    }

    if (!scan->debugaltlink_view_valid &&
        strcmp(name, ".gnu_debugaltlink") == 0) {
      const char *debugaltlink_data;
      size_t debugaltlink_name_len;

      if (!elf_get_view(state, source, (off_t)shdr->sh_offset, shdr->sh_size,
                        error_callback, data, &scan->debugaltlink_view)) {
        return 0;
      }

      scan->debugaltlink_view_valid = 1;
      debugaltlink_data = (const char *)scan->debugaltlink_view.view.data;
      debugaltlink_name_len = strnlen(debugaltlink_data, shdr->sh_size);
      if (debugaltlink_name_len < shdr->sh_size) {
        scan->debugaltlink_name = debugaltlink_data;
        // Include terminating zero.
        debugaltlink_name_len += 1;

        scan->debugaltlink_buildid_data =
            debugaltlink_data + debugaltlink_name_len;
        scan->debugaltlink_buildid_size =
            (uint32_t)(shdr->sh_size - debugaltlink_name_len);
      }
    }

    if (!is_debug && !scan->gnu_debugdata_view_valid &&
        strcmp(name, ".gnu_debugdata") == 0) {
      if (!elf_get_view(state, source, (off_t)shdr->sh_offset, shdr->sh_size,
                        error_callback, data, &scan->gnu_debugdata_view)) {
        return 0;
      }

      scan->gnu_debugdata_size = shdr->sh_size;
      scan->gnu_debugdata_view_valid = 1;
    }

    // Read the .opd section on PowerPC64 ELFv1.
    if (ehdr->e_machine == EM_PPC64 && (ehdr->e_flags & EF_PPC64_ABI) < 2 &&
        shdr->sh_type == SHT_PROGBITS && strcmp(name, ".opd") == 0) {
      if (!elf_get_view(state, source, (off_t)shdr->sh_offset, shdr->sh_size,
                        error_callback, data, &scan->opd.view)) {
        return 0;
      }

      scan->opd.addr = shdr->sh_addr;
      scan->opd.data = (const char *)scan->opd.view.view.data;
      scan->opd.size = shdr->sh_size;
      scan->opd_view_valid = 1;
    }
  }

  // The caller asks for a file with a build ID, and this one has none.
  if (source->buildid_size != 0 && !scan->buildid_view_valid) {
    return 0;
  }

  return 1;
}

// Uncompress the new compressed debug format, the official standard
// ELF approach emitted by --compress-debug-sections=zlib-gabi and =zstd.  The
// compressed data is in COMPRESSED / COMPRESSED_SIZE, and the
// function writes to *UNCOMPRESSED / *UNCOMPRESSED_SIZE.
// The result is that of stacktrail_uncompress_zdebug.

static int elf_uncompress_chdr(struct stacktrail_state *state,
                               const unsigned char *compressed,
                               size_t compressed_size,
                               stacktrail_error_callback error_callback,
                               void *data, unsigned char **uncompressed,
                               size_t *uncompressed_size) {
  b_elf_chdr chdr;
  unsigned char *po;

  *uncompressed = NULL;
  *uncompressed_size = 0;

  // The format starts with an ELF compression header.
  if (compressed_size < sizeof(b_elf_chdr)) {
    return 1;
  }

  // The lld linker can misalign a compressed section, so we can't safely read
  // the fields directly as we can for other ELF sections.  See
  // https://github.com/ianlancetaylor/libbacktrace/pull/120.
  memcpy(&chdr, compressed, sizeof(b_elf_chdr));

  po = (unsigned char *)stacktrail_alloc(state, chdr.ch_size, error_callback,
                                         data);
  if (po == NULL) {
    return 0;
  }

  switch (chdr.ch_type) {
    case ELFCOMPRESS_ZLIB:
      if (!stacktrail_uncompress_zlib(state, compressed + sizeof(b_elf_chdr),
                                      compressed_size - sizeof(b_elf_chdr),
                                      error_callback, data, po, chdr.ch_size)) {
        goto skip;
      }
      break;

    case ELFCOMPRESS_ZSTD:
      if (!stacktrail_uncompress_zstd(state, compressed + sizeof(b_elf_chdr),
                                      compressed_size - sizeof(b_elf_chdr),
                                      error_callback, data, po, chdr.ch_size)) {
        goto skip;
      }
      break;

    default:
      // Unsupported compression algorithm.
      goto skip;
  }

  *uncompressed = po;
  *uncompressed_size = chdr.ch_size;

  return 1;

skip:
  stacktrail_free(state, po, chdr.ch_size, error_callback, data);
  return 1;
}

// The views and buffers behind the debug sections of a file.

struct elf_debug_views {
  // All sections in one view.
  struct elf_view all;
  int all_valid;
  // Or a view of each section.
  struct elf_view split[DEBUG_MAX];
  unsigned char split_valid[DEBUG_MAX];
};

// Release what elf_load_debug_sections has read into SECTIONS and VIEWS.

static void elf_release_debug_sections(
    struct stacktrail_state *state, const struct debug_section_info *sections,
    struct elf_debug_views *views, stacktrail_error_callback error_callback,
    void *data) {
  unsigned int i;

  for (i = 0; i < (int)DEBUG_MAX; ++i) {
    if (sections[i].allocated) {
      stacktrail_free(state, (void *)(uintptr_t)sections[i].data,
                      sections[i].size, error_callback, data);
    }
    if (views->split_valid[i]) {
      elf_release_view(state, &views->split[i], error_callback, data);
    }
  }
  if (views->all_valid) {
    elf_release_view(state, &views->all, error_callback, data);
  }
}

// Set *MIN_OFFSET and *MAX_OFFSET to the part of the file that has the debug
// sections of SCAN, and *DEBUG_SIZE to the sum of their sizes.  Returns 0 if
// there are none.

static int elf_debug_range(const struct elf_scan *scan, off_t *min_offset,
                           off_t *max_offset, uint64_t *debug_size) {
  unsigned int i;

  *min_offset = 0;
  *max_offset = 0;
  *debug_size = 0;
  for (i = 0; i < 2 * (unsigned int)DEBUG_MAX; ++i) {
    const struct debug_section_info *const section =
        i < (int)DEBUG_MAX ? &scan->sections[i]
                           : &scan->zsections[i - (unsigned int)DEBUG_MAX];
    off_t end;

    if (section->size == 0) {
      continue;
    }
    if (*min_offset == 0 || section->offset < *min_offset) {
      *min_offset = section->offset;
    }
    end = section->offset + (off_t)section->size;
    if (end > *max_offset) {
      *max_offset = end;
    }
    *debug_size += section->size;
  }
  return *min_offset != 0 && *max_offset != 0;
}

// Read the debug sections of SCAN, which are between MIN_OFFSET and MAX_OFFSET,
// and decompress them.  A section that cannot be decompressed is empty then.
// Returns 1 on success, 0 on failure.  In both cases VIEWS, which must be all
// zero, and the sections of SCAN say what the caller has to release, or to keep
// as long as STATE.

static int elf_load_debug_sections(struct stacktrail_state *state,
                                   const struct elf_source *source,
                                   off_t min_offset, off_t max_offset,
                                   uint64_t debug_size, struct elf_scan *scan,
                                   struct elf_debug_views *views,
                                   stacktrail_error_callback error_callback,
                                   void *data) {
  struct debug_section_info *const sections = scan->sections;
  struct debug_section_info *const zsections = scan->zsections;
  unsigned int using_all;
  unsigned int i;

  // Read all the debug sections in a single view, since they are
  // probably adjacent in the file.  If any of the sections are
  // uncompressed, the state keeps this view, unless they cannot be used.
  //
  // If the debug sections span 512 MiB or more, and at least 64 KiB of that are
  // gaps between them, read them individually.  In a damaged file
  // the sum of the sizes can wrap; both ways check the range that they read.

  if (max_offset - min_offset < 0x20000000 ||
      (uint64_t)(max_offset - min_offset) < debug_size + 0x10000) {
    if (!elf_get_view(state, source, min_offset,
                      (uint64_t)(max_offset - min_offset), error_callback, data,
                      &views->all)) {
      return 0;
    }
    views->all_valid = 1;
  }

  using_all = 0;
  for (i = 0; i < (int)DEBUG_MAX; ++i) {
    // The old format counts only without the new one.
    struct debug_section_info *const section =
        sections[i].size != 0 ? &sections[i] : &zsections[i];

    if (section->size == 0) {
      continue;
    }
    if (views->all_valid) {
      section->data = ((const unsigned char *)views->all.view.data +
                       (section->offset - min_offset));
      using_all += section == &sections[i];
      continue;
    }
    if (!elf_get_view(state, source, section->offset, section->size,
                      error_callback, data, &views->split[i])) {
      return 0;
    }
    views->split_valid[i] = 1;
    section->data = (const unsigned char *)views->split[i].view.data;
  }

  for (i = 0; i < (int)DEBUG_MAX; ++i) {
    const int is_old = sections[i].size == 0 && zsections[i].size > 0;
    unsigned char *uncompressed_data;
    size_t uncompressed_size;

    if (is_old) {
      // The old format (--compress-debug-sections=zlib-gnu).
      if (!stacktrail_uncompress_zdebug(
              state, zsections[i].data, zsections[i].size, error_callback, data,
              &uncompressed_data, &uncompressed_size)) {
        return 0;
      }
    } else if (sections[i].size != 0 && sections[i].compressed) {
      // The official ELF format (--compress-debug-sections=zlib-gabi,
      // --compress-debug-sections=zstd).
      if (!elf_uncompress_chdr(state, sections[i].data, sections[i].size,
                               error_callback, data, &uncompressed_data,
                               &uncompressed_size)) {
        return 0;
      }
    } else {
      continue;
    }
    sections[i].data = uncompressed_data;
    sections[i].size = uncompressed_size;
    sections[i].compressed = 0;
    sections[i].allocated = uncompressed_data != NULL;

    if (views->split_valid[i]) {
      elf_release_view(state, &views->split[i], error_callback, data);
      views->split_valid[i] = 0;
    } else if (!is_old) {
      --using_all;
    }
  }

  if (views->all_valid && using_all == 0) {
    elf_release_view(state, &views->all, error_callback, data);
    views->all_valid = 0;
  }
  return 1;
}

static int elf_add(struct stacktrail_state *state,
                   const struct elf_source *source,
                   struct stacktrail_base_address base_address,
                   stacktrail_error_callback error_callback, void *data,
                   struct elf_result *result);

// Add the data of a separate DEBUGFILE with ROLE for the file with BASE_ADDRESS
// and OPD, and release its name.  Returns whether the file has debug info that
// can be used.  If BUILDID_SIZE is not 0, it must have the build ID
// BUILDID_DATA.  The other parameters are those of elf_add.

static int elf_add_debugfile(struct stacktrail_state *state,
                             const struct elf_debugfile *debugfile,
                             enum elf_role role,
                             struct stacktrail_base_address base_address,
                             const struct elf_ppc64_opd_data *opd,
                             const char *buildid_data, uint32_t buildid_size,
                             stacktrail_error_callback error_callback,
                             void *data, struct elf_result *result) {
  struct elf_source source;
  int ret;

  memset(&source, 0, sizeof source);
  source.role = role;
  source.filename = debugfile->filename;
  source.descriptor = debugfile->descriptor;
  source.opd = opd;
  source.buildid_data = buildid_data;
  source.buildid_size = buildid_size;
  ret = elf_add(state, &source, base_address, error_callback, data, result);

  stacktrail_free(state, debugfile->filename, debugfile->filename_size,
                  error_callback, data);
  return ret && result->found_dwarf;
}

// Add the backtrace data for the ELF file SOURCE, and set *RESULT to what was
// found.  Returns 1 on success, also if the file has neither symbols nor debug
// info, and 0 on failure; there can be symbols then too.  In both cases the
// descriptor is closed.  Returns -1, and leaves the descriptor open, if SOURCE
// is the program at the first attempt, the ELF file is ET_DYN and the state is
// not for a single file: the caller must then call elf_add on the descriptor
// again, for a module, after BASE_ADDRESS is determined.
//
// If SOURCE is in memory, this memory must stay as long as STATE if symbols or
// debug info were found.

static int elf_add(struct stacktrail_state *state,
                   const struct elf_source *source,
                   struct stacktrail_base_address base_address,
                   stacktrail_error_callback error_callback, void *data,
                   struct elf_result *result) {
  struct elf_view ehdr_view;
  b_elf_ehdr ehdr;
  off_t shoff;
  unsigned int shnum;
  unsigned int shstrndx;
  struct elf_view shdrs_view;
  int shdrs_view_valid;
  const b_elf_shdr *shdrs;
  const b_elf_shdr *shstrhdr;
  size_t shstr_size;
  off_t shstr_off;
  struct elf_view names_view;
  int names_view_valid;
  const char *names;
  unsigned int symtab_shndx;
  struct elf_scan scan;
  unsigned int i;
  struct elf_view symtab_view;
  int symtab_view_valid;
  struct elf_view strtab_view;
  int strtab_view_valid;
  const struct elf_ppc64_opd_data *opd;
  off_t min_offset;
  off_t max_offset;
  uint64_t debug_size;
  struct elf_debug_views debug_views;
  struct dwarf_sections dwarf_sections;

  memset(result, 0, sizeof *result);
  memset(&scan, 0, sizeof scan);
  memset(&debug_views, 0, sizeof debug_views);
  shdrs_view_valid = 0;
  names_view_valid = 0;
  symtab_view_valid = 0;
  strtab_view_valid = 0;

  if (!elf_get_view(state, source, 0, sizeof ehdr, error_callback, data,
                    &ehdr_view)) {
    goto fail;
  }

  memcpy(&ehdr, ehdr_view.view.data, sizeof ehdr);

  elf_release_view(state, &ehdr_view, error_callback, data);

  if (ehdr.e_ident[EI_MAG0] != ELFMAG0 || ehdr.e_ident[EI_MAG1] != ELFMAG1 ||
      ehdr.e_ident[EI_MAG2] != ELFMAG2 || ehdr.e_ident[EI_MAG3] != ELFMAG3) {
    error_callback(data, "executable file is not ELF", 0);
    goto fail;
  }
  if (ehdr.e_ident[EI_VERSION] != EV_CURRENT) {
    error_callback(data, "executable file is unrecognized ELF version", 0);
    goto fail;
  }

#if STACKTRAIL_ELF_SIZE == 32
#  define STACKTRAIL_ELFCLASS ELFCLASS32
#else
#  define STACKTRAIL_ELFCLASS ELFCLASS64
#endif

  if (ehdr.e_ident[EI_CLASS] != STACKTRAIL_ELFCLASS) {
    error_callback(data, "executable file is unexpected ELF class", 0);
    goto fail;
  }

  if (ehdr.e_ident[EI_DATA] != ELFDATA2LSB &&
      ehdr.e_ident[EI_DATA] != ELFDATA2MSB) {
    error_callback(data, "executable file has unknown endianness", 0);
    goto fail;
  }

  // If the executable is ET_DYN, it is either a PIE, or we are running
  // directly a shared library with .interp.  We need to wait for
  // dl_iterate_phdr in that case to determine the actual base_address.  For a
  // single file it is 0.
  if (source->role == ELF_ROLE_PROGRAM && ehdr.e_type == ET_DYN &&
      !state->file_only) {
    return -1;
  }

  shoff = (off_t)ehdr.e_shoff;
  shnum = ehdr.e_shnum;
  shstrndx = ehdr.e_shstrndx;

  if ((shnum == 0 || shstrndx == SHN_XINDEX) && shoff != 0) {
    struct elf_view shdr_view;
    const b_elf_shdr *shdr;

    if (!elf_get_view(state, source, shoff, sizeof *shdr, error_callback, data,
                      &shdr_view)) {
      goto fail;
    }

    shdr = (const b_elf_shdr *)shdr_view.view.data;

    if (shnum == 0) {
      shnum = (unsigned int)shdr->sh_size;
    }

    if (shstrndx == SHN_XINDEX) {
      shstrndx = shdr->sh_link;

      // Versions of the GNU binutils between 2.12 and 2.18 did
      // not handle objects with more than SHN_LORESERVE sections
      // correctly.  All large section indexes were offset by
      // 0x100.  There is more information at
      // https://sourceware.org/bugzilla/show_bug.cgi?id=5900 .
      // Fortunately these object files are easy to detect, as the
      // GNU binutils always put the section header string table
      // near the end of the list of sections.  Thus if the
      // section header string table index is larger than the
      // number of sections, then we know we have to subtract
      // 0x100 to get the real section index.
      if (shstrndx >= shnum && shstrndx >= SHN_LORESERVE + 0x100) {
        shstrndx -= 0x100;
      }
    }

    elf_release_view(state, &shdr_view, error_callback, data);
  }

  if (shnum == 0 || shstrndx == 0) {
    // Without section headers there is nothing to read.  That is the end only
    // for the executable.
    if (source->role == ELF_ROLE_PROGRAM) {
      error_callback(data, "no section headers in ELF executable", 0);
    }
    goto fail;
  }

  if (shstrndx >= shnum) {
    error_callback(data, "ELF section header string table index out of range",
                   0);
    goto fail;
  }

  // To translate PC to file/line when using DWARF, we need to find
  // the .debug_info and .debug_line sections.

  // Read the section headers, skipping the first one.

  if (!elf_get_view(state, source, (off_t)((size_t)shoff + sizeof(b_elf_shdr)),
                    (uint64_t)(shnum - 1) * sizeof(b_elf_shdr), error_callback,
                    data, &shdrs_view)) {
    goto fail;
  }
  shdrs_view_valid = 1;
  shdrs = (const b_elf_shdr *)shdrs_view.view.data;

  // Read the section names.

  shstrhdr = &shdrs[shstrndx - 1];
  shstr_size = shstrhdr->sh_size;
  shstr_off = (off_t)shstrhdr->sh_offset;

  if (!elf_get_view(state, source, shstr_off, shstrhdr->sh_size, error_callback,
                    data, &names_view)) {
    goto fail;
  }
  names_view_valid = 1;
  names = (const char *)names_view.view.data;
  if (shstr_size > 0 && names[shstr_size - 1] != '\0') {
    error_callback(data, "ELF section names are not terminated", 0);
    goto fail;
  }

  if (!elf_scan_sections(state, source, &ehdr, shdrs, shnum, names, shstr_size,
                         error_callback, data, &scan)) {
    goto fail;
  }

  // A debuginfo file may not have a useful .opd section, but we can use the
  // one from the original executable.
  opd = scan.opd_view_valid ? &scan.opd : source->opd;

  symtab_shndx = scan.symtab_shndx != 0 ? scan.symtab_shndx : scan.dynsym_shndx;
  if (symtab_shndx != 0) {
    const b_elf_shdr *symtab_shdr;
    unsigned int strtab_shndx;
    const b_elf_shdr *strtab_shdr;
    struct elf_syminfo_data *sdata;

    symtab_shdr = &shdrs[symtab_shndx - 1];
    strtab_shndx = symtab_shdr->sh_link;
    if (strtab_shndx == 0 || strtab_shndx >= shnum) {
      error_callback(data, "ELF symbol table strtab link out of range", 0);
      goto fail;
    }
    strtab_shdr = &shdrs[strtab_shndx - 1];

    if (!elf_get_view(state, source, (off_t)symtab_shdr->sh_offset,
                      symtab_shdr->sh_size, error_callback, data,
                      &symtab_view)) {
      goto fail;
    }
    symtab_view_valid = 1;

    if (!elf_get_view(state, source, (off_t)strtab_shdr->sh_offset,
                      strtab_shdr->sh_size, error_callback, data,
                      &strtab_view)) {
      goto fail;
    }
    strtab_view_valid = 1;
    if (strtab_shdr->sh_size > 0 &&
        ((const char *)strtab_view.view.data)[strtab_shdr->sh_size - 1] !=
            '\0') {
      error_callback(data, "ELF symbol names are not terminated", 0);
      goto fail;
    }

    sdata = ((struct elf_syminfo_data *)stacktrail_alloc(state, sizeof *sdata,
                                                         error_callback, data));
    if (sdata == NULL) {
      goto fail;
    }

    if (!elf_initialize_syminfo(state, base_address, symtab_view.view.data,
                                symtab_shdr->sh_size, strtab_view.view.data,
                                strtab_shdr->sh_size, shdrs, shnum,
                                error_callback, data, sdata, opd)) {
      stacktrail_free(state, sdata, sizeof *sdata, error_callback, data);
      goto fail;
    }

    // We no longer need the symbol table, but we hold on to the
    // string table as long as STATE exists.
    elf_release_view(state, &symtab_view, error_callback, data);
    symtab_view_valid = 0;
    strtab_view_valid = 0;

    result->found_sym = 1;

    stacktrail_list_append(state, &state->syminfo_data, &sdata->link);
  }

  elf_release_view(state, &shdrs_view, error_callback, data);
  shdrs_view_valid = 0;
  elf_release_view(state, &names_view, error_callback, data);
  names_view_valid = 0;

  // If the debug info is in a separate file, read that one instead.  If it
  // cannot be used or has only symbols, go on with what this file has.

  int has_debugfile = 0;
  struct elf_debugfile debugfile;
  struct elf_result other;
  if (scan.buildid_data != NULL &&
      elf_open_debugfile_by_buildid(state, scan.buildid_data, scan.buildid_size,
                                    error_callback, data, &debugfile)) {
    has_debugfile =
        elf_add_debugfile(state, &debugfile, ELF_ROLE_DEBUG, base_address, opd,
                          NULL, 0, error_callback, data, &other);
    elf_merge_result(result, &other);
  }

  if (!has_debugfile && scan.debuglink_name != NULL &&
      elf_open_debugfile_by_debuglink(state, source->filename,
                                      scan.debuglink_name, scan.debuglink_crc,
                                      error_callback, data, &debugfile)) {
    has_debugfile =
        elf_add_debugfile(state, &debugfile, ELF_ROLE_DEBUG, base_address, opd,
                          NULL, 0, error_callback, data, &other);
    elf_merge_result(result, &other);
  }

  if (has_debugfile) {
    goto done;
  }

  struct dwarf_data *common = NULL;
  // A common file must not have a common file itself: a file that refers to
  // itself would never end.
  if (source->role != ELF_ROLE_COMMON_DEBUG && scan.debugaltlink_name != NULL &&
      elf_open_debugfile_by_debuglink(state, source->filename,
                                      scan.debugaltlink_name, 0, error_callback,
                                      data, &debugfile)) {
    // Without this file the names in it are missing, but the rest is not.
    if (elf_add_debugfile(state, &debugfile, ELF_ROLE_COMMON_DEBUG,
                          base_address, opd, scan.debugaltlink_buildid_data,
                          scan.debugaltlink_buildid_size, error_callback, data,
                          &other)) {
      common = other.dwarf;
    }
    result->found_sym |= other.found_sym;
  }

  if (scan.gnu_debugdata_view_valid) {
    struct elf_source embedded;
    unsigned char *uncompressed;
    int ret;

    memset(&embedded, 0, sizeof embedded);
    ret = stacktrail_uncompress_lzma(
        state, ((const unsigned char *)scan.gnu_debugdata_view.view.data),
        scan.gnu_debugdata_size, error_callback, data, &uncompressed,
        &embedded.memory_size);

    elf_release_view(state, &scan.gnu_debugdata_view, error_callback, data);
    scan.gnu_debugdata_view_valid = 0;

    // The symbols in there are in addition to those of this file, whose own
    // debug sections still count.  There may also be nothing in there.
    if (ret && uncompressed != NULL) {
      embedded.role = ELF_ROLE_MODULE;
      embedded.filename = source->filename;
      embedded.descriptor = -1;
      embedded.memory = uncompressed;
      embedded.opd = opd;
      (void)elf_add(state, &embedded, base_address, error_callback, data,
                    &other);
      elf_merge_result(result, &other);
      if (!other.found_sym && !other.found_dwarf) {
        // Nothing refers to the data.
        stacktrail_free(state, uncompressed, embedded.memory_size,
                        error_callback, data);
      }
    }
  }

  if (!elf_debug_range(&scan, &min_offset, &max_offset, &debug_size)) {
    goto done;
  }
  if (!elf_load_debug_sections(state, source, min_offset, max_offset,
                               debug_size, &scan, &debug_views, error_callback,
                               data)) {
    goto fail;
  }

  for (i = 0; i < (int)DEBUG_MAX; ++i) {
    dwarf_sections.data[i] = scan.sections[i].data;
    dwarf_sections.size[i] = scan.sections[i].size;
  }

  if (!stacktrail_dwarf_add(state, base_address, &dwarf_sections,
                            ehdr.e_ident[EI_DATA] == ELFDATA2MSB, common,
                            error_callback, data, &result->fileline_fn,
                            &result->dwarf)) {
    goto fail;
  }

  result->found_dwarf = 1;

done:
  // We've read all we need from the file.  An error is reported, but it doesn't
  // concern the data, and the descriptor is closed anyway.
  elf_release_scan(state, &scan, error_callback, data);
  if (source->descriptor >= 0) {
    stacktrail_close(source->descriptor, error_callback, data);
  }
  return 1;

fail:
  // stacktrail_dwarf_add keeps nothing of what it could not use.
  elf_release_debug_sections(state, scan.sections, &debug_views, error_callback,
                             data);
  if (shdrs_view_valid) {
    elf_release_view(state, &shdrs_view, error_callback, data);
  }
  if (names_view_valid) {
    elf_release_view(state, &names_view, error_callback, data);
  }
  if (symtab_view_valid) {
    elf_release_view(state, &symtab_view, error_callback, data);
  }
  if (strtab_view_valid) {
    elf_release_view(state, &strtab_view, error_callback, data);
  }
  elf_release_scan(state, &scan, error_callback, data);
  if (source->descriptor >= 0) {
    stacktrail_close(source->descriptor, error_callback, data);
  }
  return 0;
}

// Data passed to phdr_callback.

struct phdr_data {
  struct stacktrail_state *state;
  stacktrail_error_callback error_callback;
  void *data;
  // What was found in all modules.
  struct elf_result *result;
  const char *exe_filename;
  int exe_descriptor;
  // Whether the next module is the first one.
  int is_first;
};

#ifdef HAVE_DL_ITERATE_PHDR

// With FDPIC, a module has no single address, and nobody looks for it by that.
#  if LIBSTACKTRAIL_IS(ABI_FDPIC)
#    define ELF_LOAD_ADDRESS(info) ((uintptr_t)0)
#  else
#    define ELF_LOAD_ADDRESS(info) ((uintptr_t)(info)->dlpi_addr)
#  endif

// Return a module that is not in a list yet, or NULL without memory.  It has
// copies of the names in the same block: the system can release the name of a
// module that is unloaded.

static struct stacktrail_loaded *elf_new_loaded(
    struct stacktrail_state *state, const char *filename, const char *name,
    uintptr_t base, stacktrail_error_callback error_callback, void *data) {
  const size_t filename_size = strlen(filename) + 1;
  const size_t name_size = strlen(name) + 1;
  struct stacktrail_loaded *loaded = stacktrail_alloc(
      state, sizeof *loaded + filename_size + name_size, error_callback, data);
  char *names;

  if (loaded == NULL) {
    return NULL;
  }
  names = (char *)(loaded + 1);
  memcpy(names, filename, filename_size);
  memcpy(names + filename_size, name, name_size);
  memset(loaded, 0, sizeof *loaded);
  loaded->filename = names;
  loaded->name = names + filename_size;
  loaded->base = base;
  return loaded;
}

// Record the module INFO for stacktrail_module.  IS_FIRST says that it is the
// executable. OpenBSD and musl can give it the invocation name, which may
// refer to another file after chdir(). Keep the loader's name for matching
// modules, but prefer an absolute path for the caller.  Return NULL if the
// module has no name, or without memory.

static struct stacktrail_loaded *elf_add_segments(
    const struct phdr_data *pd, const struct dl_phdr_info *info, int is_first) {
  struct stacktrail_base_address base_address;
  struct stacktrail_loaded *loaded;
  const char *const name = info->dlpi_name == NULL ? "" : info->dlpi_name;
  const char *filename = name;
  char *program = NULL;
  size_t program_size = 0;
  int is_complete = 1;
  size_t i;

  if (is_first) {
    program = elf_readlink(pd->state, "/proc/self/exe", pd->error_callback,
                           pd->data, &program_size);
    if (program != NULL) {
      filename = program;
    } else if (name[0] == '\0' || (!IS_ABSOLUTE_PATH(name) &&
                                   IS_ABSOLUTE_PATH(pd->exe_filename))) {
      filename = pd->exe_filename;
    }
  } else if (name[0] == '\0') {
    return NULL;
  }

  loaded = elf_new_loaded(pd->state, filename, name, ELF_LOAD_ADDRESS(info),
                          pd->error_callback, pd->data);
  if (program != NULL) {
    stacktrail_free(pd->state, program, program_size, pd->error_callback,
                    pd->data);
  }
  if (loaded == NULL) {
    return NULL;
  }

  memset(&base_address, 0, sizeof base_address);
  base_address.m = info->dlpi_addr;
  for (i = 0; i < info->dlpi_phnum; ++i) {
    if (info->dlpi_phdr[i].p_type == PT_LOAD) {
      const uintptr_t address = info->dlpi_phdr[i].p_vaddr;

      if (!stacktrail_add_segment(pd->state, loaded->filename, loaded,
                                  stacktrail_add_base(address, base_address),
                                  info->dlpi_phdr[i].p_memsz, address,
                                  pd->error_callback, pd->data)) {
        is_complete = 0;
      }
    }
  }
#  ifdef ELF_FOLLOWS_MODULES
  if (!is_complete && !is_first) {
    stacktrail_atomic_store_int(&loaded->is_incomplete, 1);
    stacktrail_atomic_store_int(&loaded->unloaded, 1);
    return NULL;
  }
#  else
  (void)is_complete;
#  endif
  return loaded;
}

#endif  // defined (HAVE_DL_ITERATE_PHDR)

// Callback passed to dl_iterate_phdr.  Load debug info from shared
// libraries.

static int
#if LIBSTACKTRAIL_IS(CPU_X86)
    __attribute__((__force_align_arg_pointer__))
#endif
    phdr_callback(struct dl_phdr_info *info, size_t size ATTRIBUTE_UNUSED,
                  void *pdata) {
  struct phdr_data *pd = (struct phdr_data *)pdata;
  struct elf_source source;
  struct elf_result result;
  int does_not_exist;
  struct stacktrail_base_address base_address;
  int is_first;
  struct stacktrail_loaded *loaded = NULL;

  is_first = pd->is_first;
  pd->is_first = 0;
#ifdef HAVE_DL_ITERATE_PHDR
  loaded = elf_add_segments(pd, info, is_first);
#endif
#ifdef ELF_FOLLOWS_MODULES
  // Without a record of the module, nobody could find out later that its names
  // do not count any more.  The first lookup in it reads it.
  if (loaded == NULL && !is_first) {
    return 0;
  }
#endif

  // The first call is for the executable.  If its descriptor is still open, it
  // is a PIE, whose address we learn here.  Most systems give it no name.
  // musl gives the one it was started with, which can be a relative path that
  // means another file by now, so don't open it again by that name.  If it is
  // at the addresses in the file, stacktrail_initialize has read it already.
  if (is_first && pd->exe_descriptor == -1 && info->dlpi_addr == 0) {
    return 0;
  }
  memset(&source, 0, sizeof source);
  source.role = ELF_ROLE_MODULE;
  if (pd->exe_descriptor != -1) {
    source.filename = pd->exe_filename;
    source.descriptor = pd->exe_descriptor;
    pd->exe_descriptor = -1;
    // Without a usable sysctl path, the loader can still tell us where
    // to look for the program's separate debug file.
    if (stacktrail_is_procfs_file(source.filename) && info->dlpi_name != NULL &&
        IS_ABSOLUTE_PATH(info->dlpi_name) &&
        stacktrail_same_file(source.descriptor, info->dlpi_name)) {
      source.filename = info->dlpi_name;
    }
  } else {
    // There is not much we can do if we don't have the module name.
    if (info->dlpi_name == NULL || info->dlpi_name[0] == '\0') {
      return 0;
    }

    source.filename = info->dlpi_name;
    source.descriptor = stacktrail_open(info->dlpi_name, pd->error_callback,
                                        pd->data, &does_not_exist);
    if (source.descriptor < 0) {
      return 0;
    }
  }

  memset(&base_address, 0, sizeof base_address);
  base_address.m = info->dlpi_addr;
  if (loaded != NULL) {
    base_address.unloaded = &loaded->unloaded;
  }
  // The symbols are in the list even if a later step failed.
  (void)elf_add(pd->state, &source, base_address, pd->error_callback, pd->data,
                &result);
  elf_merge_result(pd->result, &result);

  return 0;
}

#ifdef ELF_FOLLOWS_MODULES

// An error callback that notes in the int DATA whether memory was missing.

static void elf_note_no_memory(void *data, const char *msg ATTRIBUTE_UNUSED,
                               int errnum) {
  if (errnum == ENOMEM) {
    *(int *)data = 1;
  }
}

// Read the module NAME, which the dynamic linker has loaded at BASE.  Its names
// do not count before stacktrail_replace_loaded.  If memory was missing, return
// what was found as incomplete, or NULL if that is nothing; the next lookup
// then tries again.  A file that cannot be read is no error: the lookup finds
// no names in it.

static struct stacktrail_loaded *elf_read_loaded(struct stacktrail_state *state,
                                                 const char *name,
                                                 uintptr_t base) {
  struct stacktrail_loaded *loaded;
  struct elf_source source;
  int no_memory = 0;
  int has_names = 0;
  int does_not_exist;

  loaded =
      elf_new_loaded(state, name, name, base, elf_note_no_memory, &no_memory);
  if (loaded == NULL) {
    return NULL;
  }
  loaded->unloaded = 1;

  memset(&source, 0, sizeof source);
  source.role = ELF_ROLE_MODULE;
  source.filename = loaded->filename;
  source.descriptor = stacktrail_open(loaded->filename, elf_note_no_memory,
                                      &no_memory, &does_not_exist);
  if (source.descriptor >= 0) {
    struct stacktrail_base_address base_address;
    struct elf_result result;

    memset(&base_address, 0, sizeof base_address);
    base_address.m = base;
    base_address.unloaded = &loaded->unloaded;
    (void)elf_add(state, &source, base_address, elf_note_no_memory, &no_memory,
                  &result);
    if (result.found_sym) {
      stacktrail_store_syminfo_fn(state, elf_syminfo);
    }
    has_names = result.found_sym || result.found_dwarf;
  }
  loaded->is_incomplete = no_memory;
  return no_memory && !has_names ? NULL : loaded;
}

// Read the module at ADDR if it was loaded after the others were read.  This
// can run in a signal handler: _dl_find_object takes no lock, unlike
// dl_iterate_phdr and dladdr, and reading a module needs only system calls that
// are allowed there.  Two threads can read a module twice, which costs memory
// only.

void stacktrail_update_modules(struct stacktrail_state *state, uintptr_t addr) {
  struct dl_find_object found;
  struct stacktrail_loaded *loaded;
  const char *name;
  uintptr_t base;
  uintptr_t start;
  uintptr_t size;

  // If no module is there now, what was read about an unloaded one still
  // counts: the program may want names for old addresses.
  // NOLINTNEXTLINE(performance-no-int-to-ptr)
  if (state->file_only || _dl_find_object((void *)addr, &found) != 0) {
    return;
  }
  // The program has no name.  It was read at the start.
  name = found.dlfo_link_map->l_name;
  if (name == NULL || name[0] == '\0') {
    return;
  }

  base = found.dlfo_link_map->l_addr;
  loaded = stacktrail_loaded_at(state, addr);
  if (loaded != NULL && loaded->base == base &&
      strcmp(loaded->name, name) == 0 &&
      !stacktrail_atomic_load_int(&loaded->is_incomplete)) {
    return;
  }

  start = (uintptr_t)found.dlfo_map_start;
  size = (uintptr_t)found.dlfo_map_end - start;
  loaded = stacktrail_find_loaded(state, name, base);
  if (loaded == NULL) {
    loaded = elf_read_loaded(state, name, base);
    // Not before it is read: another thread would go on without its names.
    // Without a segment, nobody could find out later that they do not count any
    // more, so they never do.
    if (loaded != NULL &&
        !stacktrail_add_segment(state, loaded->filename, loaded, start, size,
                                start - base, stacktrail_ignore_error, NULL)) {
      loaded = NULL;
    }
  }
  // Also without memory: no name is better than one of the module that was here
  // before.
  stacktrail_replace_loaded(state, name, base, loaded, start, size);
  // What was read at the start has only the segments that the file describes,
  // and ADDR can be between them.
  if (loaded != NULL && stacktrail_loaded_at(state, addr) == NULL) {
    (void)stacktrail_add_segment(state, loaded->filename, loaded, start, size,
                                 start - base, stacktrail_ignore_error, NULL);
  }
}

// The fileline function of a state that is not for a single file.

static int elf_follow_fileline(struct stacktrail_state *state, uintptr_t pc,
                               stacktrail_full_callback callback,
                               stacktrail_error_callback error_callback,
                               void *data) {
  stacktrail_update_modules(state, pc);
  // This looks for line numbers itself.
  return elf_nodebug(state, pc, callback, error_callback, data);
}

#else  // !defined (ELF_FOLLOWS_MODULES)

// The modules that are loaded later are not read: dl_iterate_phdr waits for a
// lock, which a signal handler must not do.

void stacktrail_update_modules(struct stacktrail_state *state ATTRIBUTE_UNUSED,
                               uintptr_t addr ATTRIBUTE_UNUSED) {}

#endif  // !defined (ELF_FOLLOWS_MODULES)

// Initialize the backtrace data we need from an ELF executable.  At
// the ELF level, all we need to do is find the debug info
// sections.

int stacktrail_initialize(struct stacktrail_state *state, const char *filename,
                          int descriptor,
                          stacktrail_error_callback error_callback, void *data,
                          fileline *fileline_fn) {
  // -1: the address of the executable is not known yet.  With fdpic it never
  // is before dl_iterate_phdr.
  int ret = -1;
  struct elf_result result;
  struct phdr_data pd;

  memset(&result, 0, sizeof result);

  // When using fdpic we must use dl_iterate_phdr for all modules, including
  // the main executable, so that we can get the right base address
  // mapping.
  if (!stacktrail_using_fdpic()) {
    struct stacktrail_base_address zero_base_address;
    struct elf_source source;

    memset(&zero_base_address, 0, sizeof zero_base_address);
    memset(&source, 0, sizeof source);
    source.role = ELF_ROLE_PROGRAM;
    source.filename = filename;
    source.descriptor = descriptor;
    ret = elf_add(state, &source, zero_base_address, error_callback, data,
                  &result);
    // The symbols are in the list even if a later step failed.
    if (!ret && !result.found_sym) {
      return 0;
    }
  }

  if (!state->file_only) {
    pd.state = state;
    pd.error_callback = error_callback;
    pd.data = data;
    pd.result = &result;
    pd.exe_filename = filename;
    pd.exe_descriptor = ret < 0 ? descriptor : -1;
    pd.is_first = 1;

    dl_iterate_phdr(phdr_callback, (void *)&pd);
    // An empty iteration can return zero. Only the first callback takes
    // ownership of the descriptor and supplies the load address of a PIE.
    if (pd.exe_descriptor != -1) {
      stacktrail_close(pd.exe_descriptor, error_callback, data);
      error_callback(data, "could not find executable load address", 0);
      return 0;
    }
  }

  *fileline_fn = stacktrail_publish(
      state, result.found_sym, elf_syminfo, elf_nosyms,
      result.found_dwarf ? result.fileline_fn : elf_nodebug, elf_nodebug);
#ifdef ELF_FOLLOWS_MODULES
  if (!state->file_only) {
    *fileline_fn = elf_follow_fileline;
  }
#endif

  return 1;
}
