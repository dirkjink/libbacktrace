// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Create the backtrace state.

#include <libbacktrace/backtrace.h>
#include <libbacktrace/private/config.h>
#include <libbacktrace/private/internal.h>

#include <string.h>
#include <sys/types.h>

// An error callback for callers that pass NULL.

void backtrace_ignore_error(void *data ATTRIBUTE_UNUSED,
                            const char *msg ATTRIBUTE_UNUSED,
                            int errnum ATTRIBUTE_UNUSED) {}

// Append an entry to a list of the state.

void backtrace_list_append(struct backtrace_state *state,
                           struct backtrace_list_entry **head,
                           struct backtrace_list_entry *entry) {
  struct backtrace_list_entry **link;

  entry->next = NULL;
  link = head;
  do {
    struct backtrace_list_entry *present;

    while ((present = backtrace_list_load(state, link)) != NULL) {
      link = &present->next;
    }
    if (!state->threaded) {
      *link = entry;
      return;
    }
    // If another thread has appended an entry here, go on behind it.
  } while (!backtrace_sync_bool_compare_and_swap(link, NULL, entry));
}

// Report a frame.

int backtrace_report_frame(const struct backtrace_state *state,
                           backtrace_full_callback callback, void *data,
                           uintptr_t pc, const char *filename, int lineno,
                           const char *function, unsigned int disc,
                           int decl_lineno) {
  struct backtrace_moredata md;

  if (!state->moredata) {
    return callback(data, pc, filename, lineno, function);
  }
  memset(&md, 0, sizeof md);
  md.backtrace_version = BACKTRACE_MOREDATA_VERSION;
  md.backtrace_data = data;
  md.backtrace_discriminator = disc;
  md.backtrace_decl_lineno = decl_lineno;
  return callback(&md, pc, filename, lineno, function);
}

// Report a symbol.

void backtrace_report_symbol(const struct backtrace_state *state,
                             backtrace_syminfo_callback callback, void *data,
                             uintptr_t pc, const char *symname,
                             uintptr_t symval, uintptr_t symsize) {
  struct backtrace_moredata md;

  if (!state->moredata) {
    callback(data, pc, symname, symval, symsize);
    return;
  }
  memset(&md, 0, sizeof md);
  md.backtrace_version = BACKTRACE_MOREDATA_VERSION;
  md.backtrace_data = data;
  callback(&md, pc, symname, symval, symsize);
}

// Create the backtrace state.  This will then be passed to all the
// other routines.

struct backtrace_state *backtrace_create_state(
    const char *filename, int flags, backtrace_error_callback error_callback,
    void *data) {
  int threaded;
  int moredata;
  int file_only;
  struct backtrace_state init_state;
  struct backtrace_state *state;

  if (error_callback == NULL) {
    error_callback = backtrace_ignore_error;
  }

  threaded = (flags & BACKTRACE_FLAG_THREADED) != 0;
  moredata = (flags & BACKTRACE_FLAG_MOREDATA) != 0;
  file_only = (flags & BACKTRACE_FLAG_FILE_ONLY) != 0;
  if ((flags & ~(BACKTRACE_FLAG_THREADED | BACKTRACE_FLAG_MOREDATA |
                 BACKTRACE_FLAG_FILE_ONLY)) != 0) {
    error_callback(data, "backtrace_create_state: unsupported flag", 0);
    return NULL;
  }
  if (file_only && backtrace_using_fdpic()) {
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

  state = ((struct backtrace_state *)backtrace_alloc(&init_state, sizeof *state,
                                                     error_callback, data));
  if (state == NULL) {
    return NULL;
  }
  *state = init_state;

  return state;
}

// Release a state for a single file.

void backtrace_free_state(struct backtrace_state *state,
                          backtrace_error_callback error_callback, void *data) {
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
  backtrace_release_all_views(state);
  backtrace_free_all(state);
}
