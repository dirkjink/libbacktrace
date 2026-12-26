// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Used when backtrace configuration does not know file format.

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>

#include <stdint.h>
#include <sys/types.h>

// A trivial routine that always fails to find fileline data.

static int unknown_fileline(
    struct stacktrail_state *state, uintptr_t pc,
    stacktrail_full_callback callback,
    stacktrail_error_callback error_callback ATTRIBUTE_UNUSED, void *data) {
  return stacktrail_report_frame(state, callback, data, pc, NULL, 0, NULL, 0,
                                 0);
}

// A trivial routine that always fails to find symbol data.

static int unknown_syminfo(
    struct stacktrail_state *state ATTRIBUTE_UNUSED,
    uintptr_t addr ATTRIBUTE_UNUSED,
    stacktrail_syminfo_callback callback ATTRIBUTE_UNUSED,
    stacktrail_error_callback error_callback, void *data) {
  error_callback(data, "no symbol table: unknown executable format", -1);
  return 0;
}

// No modules are known.

void stacktrail_update_modules(struct stacktrail_state *state ATTRIBUTE_UNUSED,
                               uintptr_t addr ATTRIBUTE_UNUSED) {}

// Initialize the backtrace data when we don't know how to read the
// debug info.  This closes descriptor.

int stacktrail_initialize(struct stacktrail_state *state,
                          const char *filename ATTRIBUTE_UNUSED, int descriptor,
                          stacktrail_error_callback error_callback, void *data,
                          fileline *fileline_fn) {
  stacktrail_close(descriptor, error_callback, data);
  stacktrail_store_syminfo_fn(state, unknown_syminfo);
  *fileline_fn = unknown_fileline;
  return 1;
}
