// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Entry point for stack backtrace library.

#include <libstacktrail/stacktrail.h>

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/private/unwinder.h>

#include <stdint.h>
#include <string.h>
#include <sys/types.h>

// The main stacktrail_full routine.

// Data passed through _Unwind_Backtrace.

struct stacktrail_data {
  // See stacktrail_init_own_data.
  struct stacktrail_moredata own;
  // Number of physical frames to skip.
  int skip;
  // Number of reported frames to skip; one physical frame can report
  // several frames when functions were inlined.
  int skip_reported;
  // Library state.
  struct stacktrail_state *state;
  // Callback routine.
  stacktrail_full_callback callback;
  // Error callback routine.
  stacktrail_error_callback error_callback;
  // Data to pass to callback routines.
  void *data;
  // Value to return from stacktrail_full.
  int ret;
  // Whether there is any memory available.
  int can_alloc;
  // Whether a skipped frame has only reported that debug info is missing.
  int missing;
  // Whether a frame or an error was left after skipping.
  int found;
};

// Callbacks used while there are frames to skip.

static int skip_callback(void *vdata, uintptr_t pc, const char *filename,
                         int lineno, const char *function) {
  struct stacktrail_data *bdata =
      (struct stacktrail_data *)stacktrail_own_data(vdata);
  struct stacktrail_moredata md;

  bdata->missing = 0;
  if (bdata->skip_reported > 0) {
    --bdata->skip_reported;
    return 0;
  }
  bdata->found = 1;
  if (!bdata->state->moredata) {
    return bdata->callback(bdata->data, pc, filename, lineno, function);
  }
  md = *(const struct stacktrail_moredata *)vdata;
  md.stacktrail_data = bdata->data;
  return bdata->callback(&md, pc, filename, lineno, function);
}

// Error callback used while there are frames to skip.  Missing debug info takes
// the place of a frame, unless a frame follows: then only a part of the debug
// info could not be read.

static void skip_error_callback(void *vdata, const char *msg, int errnum) {
  struct stacktrail_data *bdata = (struct stacktrail_data *)vdata;

  if (errnum == -1 && bdata->skip_reported > 0) {
    bdata->missing = 1;
    return;
  }
  bdata->found = 1;
  bdata->error_callback(bdata->data, msg, errnum);
}

// Unwind library callback routine.  This is passed to
// _Unwind_Backtrace.

static _Unwind_Reason_Code unwind(struct _Unwind_Context *context,
                                  void *vdata) {
  struct stacktrail_data *bdata = (struct stacktrail_data *)vdata;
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

  if (bdata->skip_reported > 0) {
    if (bdata->can_alloc) {
      bdata->ret = stacktrail_pcinfo(bdata->state, pc, skip_callback,
                                     skip_error_callback, bdata);
      if (bdata->missing) {
        --bdata->skip_reported;
        bdata->missing = 0;
      }
    } else {
      --bdata->skip_reported;
    }
  } else if (bdata->can_alloc) {
    bdata->found = 1;
    bdata->ret = stacktrail_pcinfo(bdata->state, pc, bdata->callback,
                                   bdata->error_callback, bdata->data);
  } else {
    bdata->found = 1;
    bdata->ret = stacktrail_report_frame(bdata->state, bdata->callback,
                                         bdata->data, pc, NULL, 0, NULL, 0, 0);
  }

  if (bdata->ret != 0) {
    return _URC_END_OF_STACK;
  }

  return _URC_NO_REASON;
}

// Get a stack backtrace.

int __attribute__((noinline)) stacktrail_full(
    struct stacktrail_state *state, int skip, stacktrail_full_callback callback,
    stacktrail_error_callback error_callback, void *data) {
  struct stacktrail_data bdata;
  _Unwind_Reason_Code result;
  void *p;

  if (error_callback == NULL) {
    error_callback = stacktrail_ignore_error;
  }

  if (state->file_only) {
    error_callback(data, "no stack trace with a state for a single file", 0);
    return 0;
  }

  // Skip the frame of this function; there are no inlined functions in
  // it.  Count the other frames to skip as they are reported.
  stacktrail_init_own_data(&bdata.own);
  bdata.skip = skip < 0 ? 0 : 1;
  bdata.skip_reported = skip;
  bdata.state = state;
  bdata.callback = callback;
  bdata.error_callback = error_callback;
  bdata.data = data;
  bdata.ret = 0;

  // If we can't allocate any memory at all, don't try to read the
  // file/line information.  What was read before needs no memory.
  if (stacktrail_load_fileline_fn(state) != NULL) {
    bdata.can_alloc = 1;
  } else {
    p = stacktrail_alloc(state, 4096, NULL, NULL);
    bdata.can_alloc = p != NULL;
    stacktrail_free(state, p, 4096, NULL, NULL);
  }

  bdata.missing = 0;
  bdata.found = 0;
  result = _Unwind_Backtrace(unwind, &bdata);
  if (!bdata.found) {
    error_callback(data, "no frame left in the backtrace", 0);
  } else if (bdata.ret == 0 && stacktrail_is_cut_off(result)) {
    error_callback(data, "the backtrace is incomplete", 0);
  }
  return bdata.ret;
}
