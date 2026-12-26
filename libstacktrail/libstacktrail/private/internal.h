// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Internal header file for stack backtrace library.

#pragma once

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/platform_config.h>
#include <libstacktrail/stacktrail.h>

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/types.h>

#define ATTRIBUTE_UNUSED __attribute__((__unused__))
#define ATTRIBUTE_MALLOC __attribute__((__malloc__))
#define ATTRIBUTE_FALLTHROUGH __attribute__((__fallthrough__))

// The atomic builtins of the compiler, which the configuration requires.

#define stacktrail_sync_bool_compare_and_swap(p, old, value) \
  __sync_bool_compare_and_swap((p), (old), (value))
#define stacktrail_sync_lock_test_and_set(p, value) \
  __sync_lock_test_and_set((p), (value))
#define stacktrail_sync_lock_release(p) __sync_lock_release((p))
#define stacktrail_sync_fetch_and_add(p, value) \
  __sync_fetch_and_add((p), (value))
#define stacktrail_atomic_load_pointer(p) __atomic_load_n((p), __ATOMIC_ACQUIRE)
#define stacktrail_atomic_load_int(p) __atomic_load_n((p), __ATOMIC_ACQUIRE)
#define stacktrail_atomic_store_pointer(p, v) \
  __atomic_store_n((p), (v), __ATOMIC_RELEASE)
#define stacktrail_atomic_store_int(p, v) \
  __atomic_store_n((p), (v), __ATOMIC_RELEASE)

// The type of the function that collects file/line information.  This
// is like stacktrail_pcinfo.

typedef int (*fileline)(struct stacktrail_state *state, uintptr_t pc,
                        stacktrail_full_callback callback,
                        stacktrail_error_callback error_callback, void *data);

// The type of the function that collects symbol information.  This is
// like stacktrail_syminfo: it returns 1 if it has called CALLBACK, and 0 after
// an error.

typedef int (*syminfo)(struct stacktrail_state *state, uintptr_t pc,
                       stacktrail_syminfo_callback callback,
                       stacktrail_error_callback error_callback, void *data);

// The first member of every entry in the lists of the state below, so that a
// pointer to the entry is also a pointer to this structure.

struct stacktrail_list_entry {
  // The next entry, or NULL.  Another thread can append one at any time.
  struct stacktrail_list_entry *next;
};

// What the backtrace state pointer points to.

struct stacktrail_state {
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
  // with stacktrail_atomic_* and stacktrail_sync_bool_compare_and_swap: a
  // thread fills in what it adds completely, and then stores the pointer to it,
  // or appends it to the end of a list.  An entry stays in its list; what is
  // added to it later, such as the lines of a unit, is stored the same way.
  // Threads that initialize at the same time each add their own data.
  //
  // The function that returns file/line information.
  fileline fileline_fn;
  // The data to pass to FILELINE_FN: the modules with DWARF.
  struct stacktrail_list_entry *fileline_data;
  // The function that returns symbol information.
  syminfo syminfo_fn;
  // The data to pass to SYMINFO_FN.
  struct stacktrail_list_entry *syminfo_data;
  // The modules that were loaded, for stacktrail_module.
  struct stacktrail_list_entry *modules;
  // For Windows: what is known of the DLLs that the program loads later.
  void *follower;
  // Whether initializing the file/line information failed.
  int fileline_initialization_failed;
  // The lock for the freelist.
  int lock_alloc;
  // The freelist when using mmap.
  struct stacktrail_freelist_struct *freelist;
  // What stacktrail_free_state has to release.  Only a state with FILE_ONLY
  // records it: any other state stays until the program ends.  The memory from
  // mmap or from malloc, this structure included, and the views of files.  In
  // another state, BLOCKS has the memory of stacktrail_reserve, which must not
  // go back to the system.
  struct stacktrail_block *blocks;
  struct stacktrail_view_record *views;
};

// Access to the members of STATE without a lock, for states with and without
// threads.

static inline fileline stacktrail_load_fileline_fn(
    struct stacktrail_state *state) {
  if (!state->threaded) {
    return state->fileline_fn;
  }
  return stacktrail_atomic_load_pointer(&state->fileline_fn);
}

static inline syminfo stacktrail_load_syminfo_fn(
    struct stacktrail_state *state) {
  if (!state->threaded) {
    return state->syminfo_fn;
  }
  return stacktrail_atomic_load_pointer(&state->syminfo_fn);
}

static inline void stacktrail_store_syminfo_fn(struct stacktrail_state *state,
                                               syminfo syminfo_fn) {
  if (!state->threaded) {
    state->syminfo_fn = syminfo_fn;
  } else {
    stacktrail_atomic_store_pointer(&state->syminfo_fn, syminfo_fn);
  }
}

// Return the entry that LINK points to, or NULL at the end of the list.  LINK
// is the head of a list in STATE or the member next of an entry.

static inline struct stacktrail_list_entry *stacktrail_list_load(
    const struct stacktrail_state *state, struct stacktrail_list_entry **link) {
  if (!state->threaded) {
    return *link;
  }
  return stacktrail_atomic_load_pointer(link);
}

// Append ENTRY to the list that starts at HEAD in STATE.  Other threads can
// read ENTRY at once, so it must be complete.

extern void stacktrail_list_append(struct stacktrail_state *state,
                                   struct stacktrail_list_entry **head,
                                   struct stacktrail_list_entry *entry);

// Open a file for reading.  Returns -1 on error.  If DOES_NOT_EXIST
// is not NULL, *DOES_NOT_EXIST will be set to 0 normally and set to the
// errno value if the file does not exist or must not be read.  If the file does
// not exist and DOES_NOT_EXIST is not NULL, the function will return -1 and
// will not call ERROR_CALLBACK.  On other errors, or if DOES_NOT_EXIST is NULL,
// the function will call ERROR_CALLBACK before returning.
extern int stacktrail_open(const char *filename,
                           stacktrail_error_callback error_callback, void *data,
                           int *does_not_exist);

#ifdef HAVE_WINDOWS_H

// Open the file of the loaded MODULE, an HMODULE, or of the program if it is
// NULL.  The path can have any length and characters that a file name in the
// code page of the program cannot have.  Returns and reports errors like
// stacktrail_open.
extern int stacktrail_open_module(struct stacktrail_state *state, void *module,
                                  stacktrail_error_callback error_callback,
                                  void *data, int *does_not_exist);

// Return the path of the loaded MODULE in UTF-8, in memory from
// stacktrail_alloc, or NULL after an error.
extern char *stacktrail_module_path(struct stacktrail_state *state,
                                    void *module,
                                    stacktrail_error_callback error_callback,
                                    void *data);

#endif

// A view of the contents of a file.  This supports mmap when
// available.  A view will remain in memory even after stacktrail_close
// is called on the file descriptor from which the view was
// obtained.

struct stacktrail_view {
  // The data that the caller requested.
  const void *data;
  // The base of the view.
  void *base;
  // The total length of the view.
  size_t len;
};

// Create a view of SIZE bytes from DESCRIPTOR at OFFSET.  Store the
// result in *VIEW.  Returns 1 on success, 0 on error.
extern int stacktrail_get_view(struct stacktrail_state *state, int descriptor,
                               off_t offset, uint64_t size,
                               stacktrail_error_callback error_callback,
                               void *data, struct stacktrail_view *view);

// Release a view created by stacktrail_get_view.
extern void stacktrail_release_view(struct stacktrail_state *state,
                                    struct stacktrail_view *view,
                                    stacktrail_error_callback error_callback,
                                    void *data);

// Release all views of STATE, which has the flag FILE_ONLY.

extern void stacktrail_release_all_views(struct stacktrail_state *state);

// Close a file opened by stacktrail_open.  Returns 1 on success, 0 on
// error.

extern int stacktrail_close(int descriptor,
                            stacktrail_error_callback error_callback,
                            void *data);

// Sort without using memory.

extern void stacktrail_qsort(void *base, size_t count, size_t size,
                             int (*compar)(const void *, const void *));

// Allocate memory.  This is like malloc.  If ERROR_CALLBACK is NULL,
// this does not report an error, it just returns NULL.

extern void *stacktrail_alloc(struct stacktrail_state *state, size_t size,
                              stacktrail_error_callback error_callback,
                              void *data) ATTRIBUTE_MALLOC;

// Free memory allocated by stacktrail_alloc.  If ERROR_CALLBACK is
// NULL, this does not report an error.

extern void stacktrail_free(struct stacktrail_state *state, void *mem,
                            size_t size,
                            stacktrail_error_callback error_callback,
                            void *data);

// Free all memory of STATE, which has the flag FILE_ONLY, and STATE itself.

extern void stacktrail_free_all(struct stacktrail_state *state);

// A growable vector of some struct.  This is used for more efficient
// allocation when we don't know the final size of some group of data
// that we want to represent as an array.

struct stacktrail_vector {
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

extern void *stacktrail_vector_grow(struct stacktrail_state *state,
                                    struct stacktrail_vector *vec, size_t size,
                                    stacktrail_error_callback error_callback,
                                    void *data);

// Finish the current allocation on VEC.  Prepare to start a new
// allocation.  The finished allocation stays valid as long as STATE.  Returns
// a pointer to the base of the finished entries, or NULL on
// failure.

extern void *stacktrail_vector_finish(struct stacktrail_state *state,
                                      struct stacktrail_vector *vec,
                                      stacktrail_error_callback error_callback,
                                      void *data);

// Release any extra space allocated for VEC.  This may change
// VEC->base.  Returns 1 on success, 0 on failure.

extern int stacktrail_vector_release(struct stacktrail_state *state,
                                     struct stacktrail_vector *vec,
                                     stacktrail_error_callback error_callback,
                                     void *data);

// Free the space managed by VEC.  This will reset VEC.

static inline void stacktrail_vector_free(
    struct stacktrail_state *state, struct stacktrail_vector *vec,
    stacktrail_error_callback error_callback, void *data) {
  vec->alc += vec->size;
  vec->size = 0;
  stacktrail_vector_release(state, vec, error_callback, data);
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

extern int stacktrail_initialize(struct stacktrail_state *state,
                                 const char *filename, int descriptor,
                                 stacktrail_error_callback error_callback,
                                 void *data, fileline *fileline_fn);

// Return a copy of NAME for stacktrail_add_segment: the system can release the
// name of a module that is unloaded.  Return NULL without memory.

extern const char *stacktrail_module_name(
    struct stacktrail_state *state, const char *name,
    stacktrail_error_callback error_callback, void *data);

// A module that the dynamic linker has loaded, for a platform that looks at
// each lookup whether it is still there.

struct stacktrail_loaded {
  // The path for stacktrail_module.
  const char *filename;
  // The name and the address that the dynamic linker has for it.
  const char *name;
  uintptr_t base;
  // Whether another module was found at its address.  Accessed with
  // stacktrail_atomic_*.
  int unloaded;
  // Whether memory was missing while it was read, so that names can be missing.
  // Accessed with stacktrail_atomic_*.
  int is_incomplete;
};

// Return the module that was recorded for ADDR and is not known to be unloaded,
// or NULL.

extern struct stacktrail_loaded *stacktrail_loaded_at(
    struct stacktrail_state *state, uintptr_t addr);

// Return the module with NAME at BASE, which can be unloaded, or NULL.  One
// that is incomplete does not count.

extern struct stacktrail_loaded *stacktrail_find_loaded(
    struct stacktrail_state *state, const char *name, uintptr_t base);

// The module with NAME at BASE is now at the SIZE bytes from START, so other
// modules there are not loaded any more.  LOADED is what was read of it, which
// counts from now on instead of an incomplete copy, or NULL if there was no
// memory.

extern void stacktrail_replace_loaded(struct stacktrail_state *state,
                                      const char *name, uintptr_t base,
                                      struct stacktrail_loaded *loaded,
                                      uintptr_t start, uintptr_t size);

// Record that SIZE bytes at START belong to the module FILENAME, whose file has
// them at FILE_ADDRESS.  The readers call this for a state without FILE_ONLY.
// FILENAME must stay valid.  LOADED is NULL if the platform does not use it.
// Returns 1 on success, 0 on error.

extern int stacktrail_add_segment(struct stacktrail_state *state,
                                  const char *filename,
                                  struct stacktrail_loaded *loaded,
                                  uintptr_t start, uintptr_t size,
                                  uintptr_t file_address,
                                  stacktrail_error_callback error_callback,
                                  void *data);

// Pass the module of ADDR to CALLBACK.  STATE is initialized.

extern void stacktrail_find_module(struct stacktrail_state *state,
                                   uintptr_t addr,
                                   stacktrail_module_callback callback,
                                   void *data);

// Record the modules that were loaded since the last lookup, or at least the
// one at ADDR, if the platform follows them.  Like stacktrail_initialize, each
// file format has its own.

extern void stacktrail_update_modules(struct stacktrail_state *state,
                                      uintptr_t addr);

// The last step of stacktrail_initialize: store the function that returns
// symbols in STATE, SYMS if FOUND_SYM and else NOSYMS, unless another thread
// has stored one already that has symbols.  Return the function for lines that
// the caller of stacktrail_initialize stores: the one that is in STATE already,
// or OWN if there is none or only NODEBUG.

extern fileline stacktrail_publish(struct stacktrail_state *state,
                                   int found_sym, syminfo syms, syminfo nosyms,
                                   fileline own, fileline nodebug);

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

#if LIBSTACKTRAIL_IS(ABI_FDPIC) && defined(HAVE_DL_ITERATE_PHDR) && \
    (defined(HAVE_LINK_H) || defined(HAVE_SYS_LINK_H))

#  ifdef HAVE_LINK_H
#    include <link.h>
#  endif
#  ifdef HAVE_SYS_LINK_H
#    include <sys/link.h>
#  endif

#  define stacktrail_using_fdpic() (1)

struct stacktrail_base_address {
  struct elf32_fdpic_loadaddr m;
  const int *unloaded;
};

#  define stacktrail_add_base(pc, base) \
    ((uintptr_t)(__RELOC_POINTER((pc), (base).m)))

#else  // not LIBSTACKTRAIL_IS(ABI_FDPIC)

#  define stacktrail_using_fdpic() (0)

struct stacktrail_base_address {
  uintptr_t m;
  // The member of struct stacktrail_loaded, or NULL if nobody looks whether the
  // module is still there.
  const int *unloaded;
};

#  define stacktrail_add_base(pc, base) ((pc) + (base).m)

#endif  // not LIBSTACKTRAIL_IS(ABI_FDPIC)

// Return whether what was read about a module does not count any more, because
// another one is at its address.  UNLOADED is a member of struct
// stacktrail_base_address.

static inline int stacktrail_is_unloaded(const int *unloaded) {
  return unloaded != NULL && stacktrail_atomic_load_int(unloaded);
}

// Return whether a section with SIZE bytes at OFFSET can be in a file and in
// memory: not at the start of the file, where the header is, with an end that
// off_t can hold and a size that size_t can hold.  size_t can be the smaller
// one: the readers calculate with both before they read the section, and an end
// belongs into off_t.

static inline int stacktrail_is_file_range(uint64_t offset, uint64_t size) {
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

extern int stacktrail_dwarf_add(struct stacktrail_state *state,
                                struct stacktrail_base_address base_address,
                                const struct dwarf_sections *dwarf_sections,
                                int is_bigendian,
                                struct dwarf_data *fileline_altlink,
                                stacktrail_error_callback error_callback,
                                void *data, fileline *fileline_fn,
                                struct dwarf_data **fileline_entry);

// Return file/line information from the DWARF modules in STATE, or the
// name from the symbol table for a PC in none of them.  This is the
// function that stacktrail_dwarf_add returns.

extern int stacktrail_dwarf_fileline(struct stacktrail_state *state,
                                     uintptr_t pc,
                                     stacktrail_full_callback callback,
                                     stacktrail_error_callback error_callback,
                                     void *data);

// Return the name in the symbol table for PC, without a file and a line, for
// a program without debug info.  NOSYMS is the syminfo function of the reader
// for a state without symbols; in this case report the error MESSAGE.  If
// STATE has DWARF after all, use that.

extern int stacktrail_symbol_fileline(struct stacktrail_state *state,
                                      uintptr_t pc, syminfo nosyms,
                                      const char *message,
                                      stacktrail_full_callback callback,
                                      stacktrail_error_callback error_callback,
                                      void *data);

// Current expected stacktrail_moredata version.
#define STACKTRAIL_MOREDATA_VERSION (4)

// Call CALLBACK for a frame or a symbol.  DATA is what the user passed; if
// STATE has the flag MOREDATA, CALLBACK gets it in a struct
// stacktrail_moredata. Every result reaches a callback this way.  DISC is the
// discriminator and DECL_LINENO the line of the declaration, both 0 if not
// known.

extern int stacktrail_report_frame(const struct stacktrail_state *state,
                                   stacktrail_full_callback callback,
                                   void *data, uintptr_t pc,
                                   const char *filename, int lineno,
                                   const char *function, unsigned int disc,
                                   int decl_lineno);

extern void stacktrail_report_symbol(const struct stacktrail_state *state,
                                     stacktrail_syminfo_callback callback,
                                     void *data, uintptr_t pc,
                                     const char *symname, uintptr_t symval,
                                     uintptr_t symsize);

// The start of the data that the library passes to a callback of its own.  Set
// up by stacktrail_init_own_data, it looks like a struct stacktrail_moredata
// that refers to itself.  So stacktrail_own_data finds the data with and
// without the flag MOREDATA.

static inline void stacktrail_init_own_data(struct stacktrail_moredata *own) {
  *own = (struct stacktrail_moredata){
      .stacktrail_version = STACKTRAIL_MOREDATA_VERSION,
      .stacktrail_data = own};
}

static inline void *stacktrail_own_data(void *data) {
  return ((struct stacktrail_moredata *)data)->stacktrail_data;
}

// An error callback that does nothing.  The public functions use it when
// the caller passes NULL, so that the code behind them can call the
// error callback without a check.

extern void stacktrail_ignore_error(void *data, const char *msg, int errnum);
