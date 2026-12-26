// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Internal header file for stack backtrace library.

#pragma once

#include <libbacktrace/backtrace.h>
#include <libbacktrace/private/platform_config.h>

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/types.h>

#define ATTRIBUTE_UNUSED __attribute__((__unused__))
#define ATTRIBUTE_MALLOC __attribute__((__malloc__))
#define ATTRIBUTE_FALLTHROUGH __attribute__((__fallthrough__))

#ifdef HAVE_SYNC_FUNCTIONS

#  define backtrace_sync_bool_compare_and_swap(p, old, value) \
    __sync_bool_compare_and_swap((p), (old), (value))
#  define backtrace_sync_lock_test_and_set(p, value) \
    __sync_lock_test_and_set((p), (value))
#  define backtrace_sync_lock_release(p) __sync_lock_release((p))

#else  // !defined (HAVE_SYNC_FUNCTIONS)

// These should never be called if the sync functions are not available.

#  define backtrace_sync_bool_compare_and_swap(p, old, value) (abort(), 1)
#  define backtrace_sync_lock_test_and_set(p, value) (abort(), 0)
#  define backtrace_sync_lock_release(p) abort()

#endif  // !defined (HAVE_SYNC_FUNCTIONS)

#ifdef HAVE_ATOMIC_FUNCTIONS

// We have the atomic builtin functions.

#  define backtrace_atomic_load_pointer(p) \
    __atomic_load_n((p), __ATOMIC_ACQUIRE)
#  define backtrace_atomic_load_int(p) __atomic_load_n((p), __ATOMIC_ACQUIRE)
#  define backtrace_atomic_store_pointer(p, v) \
    __atomic_store_n((p), (v), __ATOMIC_RELEASE)
#  define backtrace_atomic_store_size_t(p, v) \
    __atomic_store_n((p), (v), __ATOMIC_RELEASE)
#  define backtrace_atomic_store_int(p, v) \
    __atomic_store_n((p), (v), __ATOMIC_RELEASE)

#else  // !defined (HAVE_ATOMIC_FUNCTIONS)
#  ifdef HAVE_SYNC_FUNCTIONS

// We have the sync functions but not the atomic functions.  Define
// the atomic ones in terms of the sync ones.

extern void *backtrace_atomic_load_pointer(void *);
extern int backtrace_atomic_load_int(int *);
extern void backtrace_atomic_store_pointer(void *, void *);
extern void backtrace_atomic_store_size_t(size_t *, size_t);
extern void backtrace_atomic_store_int(int *, int);

#  else  // !defined (HAVE_SYNC_FUNCTIONS)

// We have neither the sync nor the atomic functions.  These will
// never be called.

#    define backtrace_atomic_load_pointer(p) (abort(), (void *)NULL)
#    define backtrace_atomic_load_int(p) (abort(), 0)
#    define backtrace_atomic_store_pointer(p, v) abort()
#    define backtrace_atomic_store_size_t(p, v) abort()
#    define backtrace_atomic_store_int(p, v) abort()

#  endif  // !defined (HAVE_SYNC_FUNCTIONS)
#endif    // !defined (HAVE_ATOMIC_FUNCTIONS)

// The type of the function that collects file/line information.  This
// is like backtrace_pcinfo.

typedef int (*fileline)(struct backtrace_state *state, uintptr_t pc,
                        backtrace_full_callback callback,
                        backtrace_error_callback error_callback, void *data);

// The type of the function that collects symbol information.  This is
// like backtrace_syminfo.

typedef void (*syminfo)(struct backtrace_state *state, uintptr_t pc,
                        backtrace_syminfo_callback callback,
                        backtrace_error_callback error_callback, void *data);

// The first member of every entry in the lists of the state below, so that a
// pointer to the entry is also a pointer to this structure.

struct backtrace_list_entry {
  // The next entry, or NULL.  Another thread can append one at any time.
  struct backtrace_list_entry *next;
};

// What the backtrace state pointer points to.

struct backtrace_state {
  // The name of the executable.
  const char *filename;
  // Non-zero if threaded.
  int threaded;
  // Non-zero if passing additional data.
  int moredata;
  // Non-zero if FILENAME is the only module, at the addresses in the file.
  int file_only;
  // There is no lock for the members from here to
  // fileline_initialization_failed.  If threaded, they are only accessed
  // with backtrace_atomic_* and backtrace_sync_bool_compare_and_swap: a thread
  // fills in what it adds completely, and then stores the pointer to it, or
  // appends it to the end of a list.  An entry stays in its list; what is
  // added to it later, such as the lines of a unit, is stored the same way.
  // Threads that initialize at the same time each add their own data.
  //
  // The function that returns file/line information.
  fileline fileline_fn;
  // The data to pass to FILELINE_FN: the modules with DWARF.
  struct backtrace_list_entry *fileline_data;
  // The modules with only the line numbers of XCOFF.  They are in a list of
  // their own because their data has another type.
  struct backtrace_list_entry *xcoff_fileline_data;
  // The function that returns symbol information.
  syminfo syminfo_fn;
  // The data to pass to SYMINFO_FN.
  struct backtrace_list_entry *syminfo_data;
  // For Windows: what is known of the DLLs that the program loads later.
  void *follower;
  // Whether initializing the file/line information failed.
  int fileline_initialization_failed;
  // The lock for the freelist.
  int lock_alloc;
  // The freelist when using mmap.
  struct backtrace_freelist_struct *freelist;
};

// Access to the members of STATE without a lock, for states with and without
// threads.  Without threads, the atomic operations must not be used: they may
// not exist.

static inline fileline backtrace_load_fileline_fn(
    struct backtrace_state *state) {
  if (!state->threaded) {
    return state->fileline_fn;
  }
  return backtrace_atomic_load_pointer(&state->fileline_fn);
}

static inline syminfo backtrace_load_syminfo_fn(struct backtrace_state *state) {
  if (!state->threaded) {
    return state->syminfo_fn;
  }
  return backtrace_atomic_load_pointer(&state->syminfo_fn);
}

static inline void backtrace_store_syminfo_fn(struct backtrace_state *state,
                                              syminfo syminfo_fn) {
  if (!state->threaded) {
    state->syminfo_fn = syminfo_fn;
  } else {
    backtrace_atomic_store_pointer(&state->syminfo_fn, syminfo_fn);
  }
}

// Return the entry that LINK points to, or NULL at the end of the list.  LINK
// is the head of a list in STATE or the member next of an entry.

static inline struct backtrace_list_entry *backtrace_list_load(
    const struct backtrace_state *state, struct backtrace_list_entry **link) {
  if (!state->threaded) {
    return *link;
  }
  return backtrace_atomic_load_pointer(link);
}

// Append ENTRY to the list that starts at HEAD in STATE.  Other threads can
// read ENTRY at once, so it must be complete.

extern void backtrace_list_append(struct backtrace_state *state,
                                  struct backtrace_list_entry **head,
                                  struct backtrace_list_entry *entry);

// Open a file for reading.  Returns -1 on error.  If DOES_NOT_EXIST
// is not NULL, *DOES_NOT_EXIST will be set to 0 normally and set to the
// errno value if the file does not exist or must not be read.  If the file does
// not exist and DOES_NOT_EXIST is not NULL, the function will return -1 and
// will not call ERROR_CALLBACK.  On other errors, or if DOES_NOT_EXIST is NULL,
// the function will call ERROR_CALLBACK before returning.
extern int backtrace_open(const char *filename,
                          backtrace_error_callback error_callback, void *data,
                          int *does_not_exist);

#ifdef HAVE_WINDOWS_H

// Open the file of the loaded MODULE, an HMODULE, or of the program if it is
// NULL.  The path can have any length and characters that a file name in the
// code page of the program cannot have.  Returns and reports errors like
// backtrace_open.
extern int backtrace_open_module(struct backtrace_state *state, void *module,
                                 backtrace_error_callback error_callback,
                                 void *data, int *does_not_exist);

#endif

// A view of the contents of a file.  This supports mmap when
// available.  A view will remain in memory even after backtrace_close
// is called on the file descriptor from which the view was
// obtained.

struct backtrace_view {
  // The data that the caller requested.
  const void *data;
  // The base of the view.
  void *base;
  // The total length of the view.
  size_t len;
};

// Create a view of SIZE bytes from DESCRIPTOR at OFFSET.  Store the
// result in *VIEW.  Returns 1 on success, 0 on error.
extern int backtrace_get_view(struct backtrace_state *state, int descriptor,
                              off_t offset, uint64_t size,
                              backtrace_error_callback error_callback,
                              void *data, struct backtrace_view *view);

// Release a view created by backtrace_get_view.
extern void backtrace_release_view(struct backtrace_state *state,
                                   struct backtrace_view *view,
                                   backtrace_error_callback error_callback,
                                   void *data);

// Close a file opened by backtrace_open.  Returns 1 on success, 0 on
// error.

extern int backtrace_close(int descriptor,
                           backtrace_error_callback error_callback, void *data);

// Sort without using memory.

extern void backtrace_qsort(void *base, size_t count, size_t size,
                            int (*compar)(const void *, const void *));

// Allocate memory.  This is like malloc.  If ERROR_CALLBACK is NULL,
// this does not report an error, it just returns NULL.

extern void *backtrace_alloc(struct backtrace_state *state, size_t size,
                             backtrace_error_callback error_callback,
                             void *data) ATTRIBUTE_MALLOC;

// Free memory allocated by backtrace_alloc.  If ERROR_CALLBACK is
// NULL, this does not report an error.

extern void backtrace_free(struct backtrace_state *state, void *mem,
                           size_t size, backtrace_error_callback error_callback,
                           void *data);

// A growable vector of some struct.  This is used for more efficient
// allocation when we don't know the final size of some group of data
// that we want to represent as an array.

struct backtrace_vector {
  // The base of the vector.
  void *base;
  // The number of bytes in the vector.
  size_t size;
  // The number of bytes available at the current allocation.
  size_t alc;
};

// Grow VEC by SIZE bytes.  Return a pointer to the newly allocated
// bytes.  Note that this may move the entire vector to a new memory
// location.  Returns NULL on failure.

extern void *backtrace_vector_grow(struct backtrace_state *state,
                                   struct backtrace_vector *vec, size_t size,
                                   backtrace_error_callback error_callback,
                                   void *data);

// Finish the current allocation on VEC.  Prepare to start a new
// allocation.  The finished allocation will never be freed.  Returns
// a pointer to the base of the finished entries, or NULL on
// failure.

extern void *backtrace_vector_finish(struct backtrace_state *state,
                                     struct backtrace_vector *vec,
                                     backtrace_error_callback error_callback,
                                     void *data);

// Release any extra space allocated for VEC.  This may change
// VEC->base.  Returns 1 on success, 0 on failure.

extern int backtrace_vector_release(struct backtrace_state *state,
                                    struct backtrace_vector *vec,
                                    backtrace_error_callback error_callback,
                                    void *data);

// Free the space managed by VEC.  This will reset VEC.

static inline void backtrace_vector_free(
    struct backtrace_state *state, struct backtrace_vector *vec,
    backtrace_error_callback error_callback, void *data) {
  vec->alc += vec->size;
  vec->size = 0;
  backtrace_vector_release(state, vec, error_callback, data);
}

// Read initial debug data from a descriptor, and set the
// fileline_data, syminfo_fn, and syminfo_data fields of STATE.
// Return the fileline_fn field in *FILELINE_FN--this is done this way so
// that the synchronization code is only implemented once.  This is
// called after the descriptor has first been opened.  It will close
// the descriptor if it is no longer needed.  Returns 1 on success, 0
// on error.  There will be multiple implementations of this function,
// for different file formats.  Each system will compile the
// appropriate one.

extern int backtrace_initialize(struct backtrace_state *state,
                                const char *filename, int descriptor,
                                backtrace_error_callback error_callback,
                                void *data, fileline *fileline_fn);

// The last step of backtrace_initialize: store the function that returns
// symbols in STATE, SYMS if FOUND_SYM and else NOSYMS, unless another thread
// has stored one already that has symbols.  Return the function for lines that
// the caller of backtrace_initialize stores: the one that is in STATE already,
// or OWN if there is none or only NODEBUG.

extern fileline backtrace_publish(struct backtrace_state *state, int found_sym,
                                  syminfo syms, syminfo nosyms, fileline own,
                                  fileline nodebug);

// An enum for the DWARF sections we care about.

enum dwarf_section {
  DEBUG_INFO,
  DEBUG_LINE,
  DEBUG_ABBREV,
  DEBUG_RANGES,
  DEBUG_STR,
  DEBUG_ADDR,
  DEBUG_STR_OFFSETS,
  DEBUG_LINE_STR,
  DEBUG_RNGLISTS,

  DEBUG_MAX
};

// Data for the DWARF sections we care about.

struct dwarf_sections {
  const unsigned char *data[DEBUG_MAX];
  size_t size[DEBUG_MAX];
};

// DWARF data read from a file, used for .gnu_debugaltlink.

struct dwarf_data;

// The load address mapping.

#if LIBBACKTRACE_IS(ABI_FDPIC) && defined(HAVE_DL_ITERATE_PHDR) && \
    (defined(HAVE_LINK_H) || defined(HAVE_SYS_LINK_H))

#  ifdef HAVE_LINK_H
#    include <link.h>
#  endif
#  ifdef HAVE_SYS_LINK_H
#    include <sys/link.h>
#  endif

#  define backtrace_using_fdpic() (1)

struct backtrace_base_address {
  struct elf32_fdpic_loadaddr m;
};

#  define backtrace_add_base(pc, base) \
    ((uintptr_t)(__RELOC_POINTER((pc), (base).m)))

#else  // not LIBBACKTRACE_IS(ABI_FDPIC)

#  define backtrace_using_fdpic() (0)

struct backtrace_base_address {
  uintptr_t m;
};

#  define backtrace_add_base(pc, base) ((pc) + (base).m)

#endif  // not LIBBACKTRACE_IS(ABI_FDPIC)

// Return whether a section with SIZE bytes at OFFSET can be in a file and in
// memory: not at the start of the file, where the header is, with an end that
// off_t can hold and a size that size_t can hold.  size_t can be the smaller
// one: the readers calculate with both before they read the section, and an end
// belongs into off_t.

static inline int backtrace_is_file_range(uint64_t offset, uint64_t size) {
  const uint64_t max = sizeof(off_t) < sizeof(int64_t) ? INT32_MAX : INT64_MAX;

  return offset != 0 && offset <= max && size <= max - offset &&
         (uint64_t)(size_t)size == size;
}

// Add file/line information for a DWARF module to the list in STATE.  Returns 1
// on success, and sets *FILELINE_FN and, if FILELINE_ENTRY is not NULL,
// *FILELINE_ENTRY to the data of the module.  Returns 0 on failure; then
// nothing refers to the arguments.
//
// After success, STATE refers to the bytes of the sections and to
// FILELINE_ALTLINK, the data of the file for .gnu_debugaltlink or NULL.  Both
// must stay as long as STATE, so the caller must not release the views of the
// sections.  DWARF_SECTIONS itself is copied.

extern int backtrace_dwarf_add(struct backtrace_state *state,
                               struct backtrace_base_address base_address,
                               const struct dwarf_sections *dwarf_sections,
                               int is_bigendian,
                               struct dwarf_data *fileline_altlink,
                               backtrace_error_callback error_callback,
                               void *data, fileline *fileline_fn,
                               struct dwarf_data **fileline_entry);

// Return file/line information from the DWARF modules in STATE, or the
// name from the symbol table for a PC in none of them.  This is the
// function that backtrace_dwarf_add returns.

extern int backtrace_dwarf_fileline(struct backtrace_state *state, uintptr_t pc,
                                    backtrace_full_callback callback,
                                    backtrace_error_callback error_callback,
                                    void *data);

// Return the name in the symbol table for PC, without a file and a line, for
// a program without debug info.  NOSYMS is the syminfo function of the reader
// for a state without symbols; in this case report the error MESSAGE.  If
// STATE has DWARF after all, use that.

extern int backtrace_symbol_fileline(struct backtrace_state *state,
                                     uintptr_t pc, syminfo nosyms,
                                     const char *message,
                                     backtrace_full_callback callback,
                                     backtrace_error_callback error_callback,
                                     void *data);

// An error callback that does nothing.  The public functions use it when
// the caller passes NULL, so that the code behind them can call the
// error callback without a check.

extern void backtrace_ignore_error(void *data, const char *msg, int errnum);

// A test-only hook for elf_uncompress_zdebug.

extern int backtrace_uncompress_zdebug(struct backtrace_state *state,
                                       const unsigned char *compressed,
                                       size_t compressed_size,
                                       backtrace_error_callback error_callback,
                                       void *data, unsigned char **uncompressed,
                                       size_t *uncompressed_size);

// A test-only hook for elf_zstd_decompress.

extern int backtrace_uncompress_zstd(struct backtrace_state *state,
                                     const unsigned char *compressed,
                                     size_t compressed_size,
                                     backtrace_error_callback error_callback,
                                     void *data, unsigned char *uncompressed,
                                     size_t uncompressed_size);

// A test-only hook for elf_uncompress_lzma.

extern int backtrace_uncompress_lzma(struct backtrace_state *state,
                                     const unsigned char *compressed,
                                     size_t compressed_size,
                                     backtrace_error_callback error_callback,
                                     void *data, unsigned char **uncompressed,
                                     size_t *uncompressed_size);

// Current expected backtrace_moredata version.
#define BACKTRACE_MOREDATA_VERSION (4)
