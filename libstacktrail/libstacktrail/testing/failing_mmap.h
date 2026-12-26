// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// The requests for memory in the variant "failing_mmap" of the library.

#pragma once

// Let all requests to the system fail from now on, or none.
extern void set_mmap_fails(int fails);

// Let COUNT more requests succeed and the ones after them fail.
extern void set_mmap_fails_after(int count);

// The function that is replaced, as error messages name it: mmap, or
// VirtualAlloc on Windows.
extern const char *failing_mmap_name(void);

// The number of requests so far, the failed ones included.
extern int get_nr_mmaps(void);
