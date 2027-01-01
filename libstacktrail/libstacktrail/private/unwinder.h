// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// The <unwind.h> of unwindtrail or of the compiler, whichever
// cmake/libstacktrail-unwind.cmake has chosen.

#pragma once

#include <libstacktrail/private/config.h>

#include <unwind.h>

// Whether a walk that no callback stopped has ended before the end of the
// stack.  unwindtrail ends one after 4096 frames.  Not known for the unwinder
// of a compiler: some return another result at the end of the stack, too.
static inline int stacktrail_is_cut_off(_Unwind_Reason_Code result) {
#ifdef HAVE_UNWINDTRAIL
  return result != _URC_END_OF_STACK;
#else
  (void)result;
  return 0;
#endif
}
