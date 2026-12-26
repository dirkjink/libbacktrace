// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Entry point for stack backtrace library.

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>

#include <sys/types.h>

// This source file is compiled if the unwind library is not
// available.

int stacktrail_full(struct stacktrail_state *state ATTRIBUTE_UNUSED,
                    int skip ATTRIBUTE_UNUSED,
                    stacktrail_full_callback callback ATTRIBUTE_UNUSED,
                    stacktrail_error_callback error_callback, void *data) {
  if (error_callback == NULL) {
    error_callback = stacktrail_ignore_error;
  }
  error_callback(data, "no stack trace because unwind library not available",
                 0);
  return 0;
}

int stacktrail_simple(struct stacktrail_state *state ATTRIBUTE_UNUSED,
                      int skip ATTRIBUTE_UNUSED,
                      stacktrail_simple_callback callback ATTRIBUTE_UNUSED,
                      stacktrail_error_callback error_callback, void *data) {
  if (error_callback == NULL) {
    error_callback = stacktrail_ignore_error;
  }
  error_callback(data, "no stack trace because unwind library not available",
                 0);
  return 0;
}
