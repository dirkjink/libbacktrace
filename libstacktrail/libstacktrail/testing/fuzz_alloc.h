// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

// An allocator for the fuzz targets, linked in place of alloc.c or mmap.c:
// the internal functions run without a state that could be freed, so everything
// an input has allocated is released here before the next one.

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>

// Returns an empty state that is released with everything else.
extern struct stacktrail_state *fuzz_state(void);

// An error callback that ignores the error: input that is not valid is
// expected to report one.
extern void fuzz_ignore_error(void *data, const char *msg, int errnum);

// Releases everything allocated since the last call.
extern void fuzz_release_all(void);

// Whether something is allocated.
extern int fuzz_has_blocks(void);
