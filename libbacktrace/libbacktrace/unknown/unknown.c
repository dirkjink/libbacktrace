// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Used when backtrace configuration does not know file format.

#include <libbacktrace/backtrace.h>
#include <libbacktrace/private/config.h>
#include <libbacktrace/private/internal.h>

#include <string.h>
#include <sys/types.h>

// A trivial routine that always fails to find fileline data.

static int unknown_fileline(
    struct backtrace_state *state, uintptr_t pc,
    backtrace_full_callback callback,
    backtrace_error_callback error_callback ATTRIBUTE_UNUSED, void *data) {
  if (!state->moredata) {
    return callback(data, pc, NULL, 0, NULL);
  }
  struct backtrace_moredata md;

  memset(&md, 0, sizeof md);
  md.backtrace_version = BACKTRACE_MOREDATA_VERSION;
  md.backtrace_data = data;
  return callback((void *)&md, pc, NULL, 0, NULL);
}

// A trivial routine that always fails to find symbol data.

static void unknown_syminfo(
    struct backtrace_state *state ATTRIBUTE_UNUSED,
    uintptr_t addr ATTRIBUTE_UNUSED,
    backtrace_syminfo_callback callback ATTRIBUTE_UNUSED,
    backtrace_error_callback error_callback, void *data) {
  error_callback(data, "no symbol table: unknown executable format", -1);
}

// Initialize the backtrace data when we don't know how to read the
// debug info.  This closes descriptor.

int backtrace_initialize(struct backtrace_state *state,
                         const char *filename ATTRIBUTE_UNUSED, int descriptor,
                         backtrace_error_callback error_callback, void *data,
                         fileline *fileline_fn) {
  backtrace_close(descriptor, error_callback, data);
  state->fileline_data = NULL;
  if (!state->threaded) {
    state->syminfo_fn = unknown_syminfo;
  } else {
    backtrace_atomic_store_pointer(&state->syminfo_fn, unknown_syminfo);
  }
  *fileline_fn = unknown_fileline;
  return 1;
}
