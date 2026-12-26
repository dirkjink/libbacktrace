// SPDX-FileCopyrightText: 2018-2026 Free Software Foundation, Inc.
//
// SPDX-License-Identifier: BSD-3-Clause

// An allocator of the library that fails on request (instrumented_alloc.c).

#pragma once

#include <stdint.h>

// The number of allocations that succeeded so far.
extern uint64_t get_nr_allocs(void);
// The number of blocks that are not freed yet.
extern uint64_t get_nr_live_allocs(void);
// Make every allocation fail that comes when NR - 1 have succeeded; 0 for none.
extern void set_fail_at_alloc(uint64_t nr);
// The same, but only the first of them fails.
extern void set_fail_only_at_alloc(uint64_t nr);
// Whether the next allocation fails.
extern int at_fail_alloc_p(void);
