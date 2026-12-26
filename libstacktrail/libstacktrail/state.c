// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Create the backtrace state.

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>

#include <stdint.h>
#include <string.h>
#include <sys/types.h>

// An error callback for callers that pass NULL.

void stacktrail_ignore_error(void *data ATTRIBUTE_UNUSED,
                             const char *msg ATTRIBUTE_UNUSED,
                             int errnum ATTRIBUTE_UNUSED) {}

// Append an entry to a list of the state.

void stacktrail_list_append(struct stacktrail_state *state,
                            struct stacktrail_list_entry **head,
                            struct stacktrail_list_entry *entry) {
  struct stacktrail_list_entry **link;

  entry->next = NULL;
  link = head;
  do {
    struct stacktrail_list_entry *present;

    while ((present = stacktrail_list_load(state, link)) != NULL) {
      link = &present->next;
    }
    if (!state->threaded) {
      *link = entry;
      return;
    }
    // If another thread has appended an entry here, go on behind it.
  } while (!stacktrail_sync_bool_compare_and_swap(link, NULL, entry));
}

// Report a frame.

int stacktrail_report_frame(const struct stacktrail_state *state,
                            stacktrail_full_callback callback, void *data,
                            uintptr_t pc, const char *filename, int lineno,
                            const char *function, unsigned int disc,
                            int decl_lineno) {
  struct stacktrail_moredata md;

  if (!state->moredata) {
    return callback(data, pc, filename, lineno, function);
  }
  memset(&md, 0, sizeof md);
  md.stacktrail_version = STACKTRAIL_MOREDATA_VERSION;
  md.stacktrail_data = data;
  md.stacktrail_discriminator = disc;
  md.stacktrail_decl_lineno = decl_lineno;
  return callback(&md, pc, filename, lineno, function);
}

// Report a symbol.

void stacktrail_report_symbol(const struct stacktrail_state *state,
                              stacktrail_syminfo_callback callback, void *data,
                              uintptr_t pc, const char *symname,
                              uintptr_t symval, uintptr_t symsize) {
  struct stacktrail_moredata md;

  if (!state->moredata) {
    callback(data, pc, symname, symval, symsize);
    return;
  }
  memset(&md, 0, sizeof md);
  md.stacktrail_version = STACKTRAIL_MOREDATA_VERSION;
  md.stacktrail_data = data;
  callback(&md, pc, symname, symval, symsize);
}

// Create the backtrace state.  This will then be passed to all the
// other routines.

struct stacktrail_state *stacktrail_create_state(
    const char *filename, int flags, stacktrail_error_callback error_callback,
    void *data) {
  int threaded;
  int moredata;
  int file_only;
  struct stacktrail_state init_state;
  struct stacktrail_state *state;

  if (error_callback == NULL) {
    error_callback = stacktrail_ignore_error;
  }

  threaded = (flags & STACKTRAIL_FLAG_THREADED) != 0;
  moredata = (flags & STACKTRAIL_FLAG_MOREDATA) != 0;
  file_only = (flags & STACKTRAIL_FLAG_FILE_ONLY) != 0;
  if ((flags & ~(STACKTRAIL_FLAG_THREADED | STACKTRAIL_FLAG_MOREDATA |
                 STACKTRAIL_FLAG_FILE_ONLY)) != 0) {
    error_callback(data, "stacktrail_create_state: unsupported flag", 0);
    return NULL;
  }
  if (file_only && stacktrail_using_fdpic()) {
    error_callback(data, "FDPIC does not support reading a single file", 0);
    return NULL;
  }
  if (file_only && filename == NULL) {
    error_callback(data, "reading a single file requires its name", 0);
    return NULL;
  }

  memset(&init_state, 0, sizeof init_state);
  init_state.filename = filename;
  init_state.threaded = threaded;
  init_state.moredata = moredata;
  init_state.file_only = file_only;

  state = ((struct stacktrail_state *)stacktrail_alloc(
      &init_state, sizeof *state, error_callback, data));
  if (state == NULL) {
    return NULL;
  }
  *state = init_state;

  return state;
}

// Release a state for a single file.

void stacktrail_free_state(struct stacktrail_state *state,
                           stacktrail_error_callback error_callback,
                           void *data) {
  if (state == NULL) {
    return;
  }
  if (!state->file_only) {
    // Windows, for example, may still call the library for such a state.
    if (error_callback != NULL) {
      error_callback(data, "only the state of a single file can be freed", 0);
    }
    return;
  }

  // The records of the views are in the memory.
  stacktrail_release_all_views(state);
  stacktrail_free_all(state);
}
