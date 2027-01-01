// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// The stacktrail_simple function.

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/private/unwinder.h>
#include <libstacktrail/stacktrail.h>

#include <limits.h>
#include <stdint.h>

// The stacktrail_simple routine.

// Data passed through _Unwind_Backtrace.

struct stacktrail_simple_data {
  // Number of frames to skip.
  int skip;
  // Library state.
  struct stacktrail_state *state;
  // Callback routine.
  stacktrail_simple_callback callback;
  // Error callback routine.
  stacktrail_error_callback error_callback;
  // Data to pass to callback routine.
  void *data;
  // Value to return from backtrace.
  int ret;
  // Whether a frame was left after skipping.
  int found;
};

// Unwind library callback routine.  This is passed to
// _Unwind_Backtrace.

static _Unwind_Reason_Code simple_unwind(struct _Unwind_Context *context,
                                         void *vdata) {
  struct stacktrail_simple_data *bdata = (struct stacktrail_simple_data *)vdata;
  uintptr_t pc;
  int ip_before_insn = 0;

#ifdef HAVE_GETIPINFO
  pc = _Unwind_GetIPInfo(context, &ip_before_insn);
#else
  pc = _Unwind_GetIP(context);
#endif

  if (bdata->skip > 0) {
    --bdata->skip;
    return _URC_NO_REASON;
  }

  if (!ip_before_insn) {
    --pc;
  }

  bdata->found = 1;
  bdata->ret = bdata->callback(bdata->data, pc);

  if (bdata->ret != 0) {
    return _URC_END_OF_STACK;
  }

  return _URC_NO_REASON;
}

// Get a simple stack backtrace.

int __attribute__((noinline)) stacktrail_simple(
    struct stacktrail_state *state, int skip,
    stacktrail_simple_callback callback,
    stacktrail_error_callback error_callback, void *data) {
  struct stacktrail_simple_data bdata;
  _Unwind_Reason_Code result;

  if (error_callback == NULL) {
    error_callback = stacktrail_ignore_error;
  }

  // Skip the frame of this function too.
  bdata.skip = skip < INT_MAX ? skip + 1 : skip;
  bdata.state = state;
  bdata.callback = callback;
  bdata.error_callback = error_callback;
  bdata.data = data;
  bdata.ret = 0;
  bdata.found = 0;
  result = _Unwind_Backtrace(simple_unwind, &bdata);
  if (!bdata.found) {
    error_callback(data, "no frame left in the backtrace", 0);
  } else if (bdata.ret == 0 && stacktrail_is_cut_off(result)) {
    error_callback(data, "the backtrace is incomplete", 0);
  }
  return bdata.ret;
}
