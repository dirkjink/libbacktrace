// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// Memory allocation with an mmap(), or VirtualAlloc() on Windows, that fails
// when requested, for testing purposes.

// All header files of mmap.c, so that only its own calls are replaced.

#include <libstacktrail/testing/failing_mmap.h>

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>

#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <sys/types.h>

// The number of requests that succeed before the others fail, or -1 for all.
static int mmaps_left = -1;
static int nr_mmaps;

void set_mmap_fails(int fails) { mmaps_left = fails ? 0 : -1; }

void set_mmap_fails_after(int count) { mmaps_left = count; }

int get_nr_mmaps(void) { return nr_mmaps; }

// Count a request, and return whether it fails.  Several threads can come here,
// but not while the number of requests is limited.
static int is_failing(void) {
  (void)stacktrail_sync_fetch_and_add(&nr_mmaps, 1);
  if (mmaps_left > 0) {
    --mmaps_left;
    return 0;
  }
  return mmaps_left == 0;
}

#ifdef USE_VIRTUAL_ALLOC

#  define WIN32_LEAN_AND_MEAN
#  define NOMINMAX
#  include <windows.h>

static void *failing_virtual_alloc(void *address, size_t size, DWORD type,
                                   DWORD protection) {
  return is_failing() ? NULL : VirtualAlloc(address, size, type, protection);
}

#  define VirtualAlloc failing_virtual_alloc

#else

#  include <sys/mman.h>
#  include <unistd.h>

static void *failing_mmap(void *addr, size_t length, int prot, int flags,
                          int fd, off_t offset) {
  if (is_failing()) {
    errno = ENOMEM;
    return MAP_FAILED;
  }
  return mmap(addr, length, prot, flags, fd, offset);
}

#  define mmap failing_mmap

#endif

// The same code with the function replaced.
// NOLINTNEXTLINE(bugprone-suspicious-include)
#include <libstacktrail/mmap.c>

void use_up_memory(struct stacktrail_state *state) {
  set_mmap_fails(1);
  for (size_t size = (size_t)1 << 24; size >= 8; size /= 2) {
    while (stacktrail_alloc(state, size, NULL, NULL) != NULL) {
    }
  }
}

const char *failing_mmap_name(void) { return PAGES_FUNCTION; }
