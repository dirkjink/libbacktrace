// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Create the backtrace state.

#include <libbacktrace/backtrace.h>
#include <libbacktrace/backtrace_supported.h>
#include <libbacktrace/private/config.h>
#include <libbacktrace/private/internal.h>

#include <string.h>
#include <sys/types.h>

// An error callback for callers that pass NULL.

void backtrace_ignore_error(void *data ATTRIBUTE_UNUSED,
                            const char *msg ATTRIBUTE_UNUSED,
                            int errnum ATTRIBUTE_UNUSED) {}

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

#ifndef HAVE_SYNC_FUNCTIONS
  if (threaded) {
    error_callback(data, "backtrace library does not support threads", 0);
    return NULL;
  }
#endif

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
