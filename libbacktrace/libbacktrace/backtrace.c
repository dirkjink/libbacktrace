/* backtrace.c -- Entry point for stack backtrace library.
   Copyright (C) 2012-2026 Free Software Foundation, Inc.
   Written by Ian Lance Taylor, Google.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are
met:

    (1) Redistributions of source code must retain the above copyright
    notice, this list of conditions and the following disclaimer.

    (2) Redistributions in binary form must reproduce the above copyright
    notice, this list of conditions and the following disclaimer in
    the documentation and/or other materials provided with the
    distribution.

    (3) The name of the author may not be used to
    endorse or promote products derived from this software without
    specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT,
INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
POSSIBILITY OF SUCH DAMAGE.  */

#include <libbacktrace/backtrace.h>

#include <libbacktrace/private/config.h>
#include <libbacktrace/private/internal.h>

#include <string.h>
#include <sys/types.h>
#include <unwind.h>

/* The main backtrace_full routine.  */

/* Data passed through _Unwind_Backtrace.  */

struct backtrace_data {
  /* Number of physical frames to skip.  */
  int skip;
  /* Number of reported frames to skip; one physical frame can report
     several frames when functions were inlined.  */
  int skip_reported;
  /* Library state.  */
  struct backtrace_state *state;
  /* Callback routine.  */
  backtrace_full_callback callback;
  /* Error callback routine.  */
  backtrace_error_callback error_callback;
  /* Data to pass to callback routines.  */
  void *data;
  /* Value to return from backtrace_full.  */
  int ret;
  /* Whether there is any memory available.  */
  int can_alloc;
};

/* Callbacks used while there are frames to skip.  */

static int skip_callback_plain(struct backtrace_data *bdata,
                               struct backtrace_moredata *pmd, uintptr_t pc,
                               const char *filename, int lineno,
                               const char *function) {
  struct backtrace_moredata md;

  if (bdata->skip_reported > 0) {
    --bdata->skip_reported;
    return 0;
  }
  if (pmd == NULL) {
    return bdata->callback(bdata->data, pc, filename, lineno, function);
  }
  md = *pmd;
  md.backtrace_data = bdata->data;
  return bdata->callback(&md, pc, filename, lineno, function);
}

static int skip_callback_moredata(void *vdata, uintptr_t pc,
                                  const char *filename, int lineno,
                                  const char *function) {
  struct backtrace_moredata *pmd = (struct backtrace_moredata *)vdata;

  return skip_callback_plain((struct backtrace_data *)pmd->backtrace_data, pmd,
                             pc, filename, lineno, function);
}

static int skip_callback(void *vdata, uintptr_t pc, const char *filename,
                         int lineno, const char *function) {
  return skip_callback_plain((struct backtrace_data *)vdata, NULL, pc, filename,
                             lineno, function);
}

/* Error callback used while there are frames to skip.  */

static void skip_error_callback(void *vdata, const char *msg, int errnum) {
  struct backtrace_data *bdata = (struct backtrace_data *)vdata;

  if (errnum == -1 && bdata->skip_reported > 0) {
    --bdata->skip_reported;
    return;
  }
  bdata->error_callback(bdata->data, msg, errnum);
}

/* Unwind library callback routine.  This is passed to
   _Unwind_Backtrace.  */

static _Unwind_Reason_Code unwind(struct _Unwind_Context *context,
                                  void *vdata) {
  struct backtrace_data *bdata = (struct backtrace_data *)vdata;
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
      bdata->ret = backtrace_pcinfo(
          bdata->state, pc,
          (bdata->state->moredata ? skip_callback_moredata : skip_callback),
          skip_error_callback, bdata);
    } else {
      --bdata->skip_reported;
    }
  } else if (bdata->can_alloc) {
    bdata->ret = backtrace_pcinfo(bdata->state, pc, bdata->callback,
                                  bdata->error_callback, bdata->data);
  } else {
    if (!bdata->state->moredata) {
      bdata->ret = bdata->callback(bdata->data, pc, NULL, 0, NULL);
    } else {
      struct backtrace_moredata md;

      memset(&md, 0, sizeof md);
      md.backtrace_version = BACKTRACE_MOREDATA_VERSION;
      md.backtrace_data = bdata->data;
      bdata->ret = bdata->callback(&md, pc, NULL, 0, NULL);
    }
  }

  if (bdata->ret != 0) {
    return _URC_END_OF_STACK;
  }

  return _URC_NO_REASON;
}

/* Get a stack backtrace.  */

int __attribute__((noinline)) backtrace_full(
    struct backtrace_state *state, int skip, backtrace_full_callback callback,
    backtrace_error_callback error_callback, void *data) {
  struct backtrace_data bdata;
  void *p;

  /* Skip the frame of this function; there are no inlined functions in
     it.  Count the other frames to skip as they are reported.  */
  bdata.skip = skip < 0 ? 0 : 1;
  bdata.skip_reported = skip;
  bdata.state = state;
  bdata.callback = callback;
  bdata.error_callback = error_callback;
  bdata.data = data;
  bdata.ret = 0;

  /* If we can't allocate any memory at all, don't try to produce
     file/line information.  */
  p = backtrace_alloc(state, 4096, NULL, NULL);
  if (p == NULL) {
    bdata.can_alloc = 0;
  } else {
    backtrace_free(state, p, 4096, NULL, NULL);
    bdata.can_alloc = 1;
  }

  _Unwind_Backtrace(unwind, &bdata);
  return bdata.ret;
}
