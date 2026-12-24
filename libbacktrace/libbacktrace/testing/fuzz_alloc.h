// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

// An allocator for the fuzz targets, linked in place of alloc.c or mmap.c:
// the library never releases a state, so everything an input has allocated is
// released here before the next one.

#include <libbacktrace/private/config.h>
#include <libbacktrace/private/internal.h>

// Returns an empty state that is released with everything else.
extern struct backtrace_state *fuzz_state(void);

// An error callback that ignores the error: input that is not valid is
// expected to report one.
extern void fuzz_ignore_error(void *data, const char *msg, int errnum);

// Releases everything allocated since the last call.
extern void fuzz_release_all(void);
