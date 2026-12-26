// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Entry point for stack backtrace library.

#include <libbacktrace/backtrace.h>
#include <libbacktrace/private/config.h>
#include <libbacktrace/private/internal.h>

#include <sys/types.h>

// This source file is compiled if the unwind library is not
// available.

int backtrace_full(struct backtrace_state *state ATTRIBUTE_UNUSED,
                   int skip ATTRIBUTE_UNUSED,
                   backtrace_full_callback callback ATTRIBUTE_UNUSED,
                   backtrace_error_callback error_callback, void *data) {
  if (error_callback == NULL) {
    error_callback = backtrace_ignore_error;
  }
  error_callback(data, "no stack trace because unwind library not available",
                 0);
  return 0;
}

int backtrace_simple(struct backtrace_state *state ATTRIBUTE_UNUSED,
                     int skip ATTRIBUTE_UNUSED,
                     backtrace_simple_callback callback ATTRIBUTE_UNUSED,
                     backtrace_error_callback error_callback, void *data) {
  if (error_callback == NULL) {
    error_callback = backtrace_ignore_error;
  }
  error_callback(data, "no stack trace because unwind library not available",
                 0);
  return 0;
}
