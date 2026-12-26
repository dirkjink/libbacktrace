// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// Memory allocation with an mmap() that fails when requested, for testing
// purposes.

// All header files of mmap.c, so that only its own calls are replaced.

#include <libstacktrail/testing/failing_mmap.h>

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>

#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <unistd.h>

static void *failing_mmap(void *addr, size_t length, int prot, int flags,
                          int fd, off_t offset);

#define mmap failing_mmap
// The same code with the function replaced.
// NOLINTNEXTLINE(bugprone-suspicious-include)
#include <libstacktrail/mmap.c>
#undef mmap

static int mmap_fails;
static int nr_mmaps;

void set_mmap_fails(int fails) { mmap_fails = fails; }

int get_nr_mmaps(void) { return nr_mmaps; }

static void *failing_mmap(void *addr, size_t length, int prot, int flags,
                          int fd, off_t offset) {
  ++nr_mmaps;
  if (mmap_fails) {
    errno = ENOMEM;
    return MAP_FAILED;
  }
  return mmap(addr, length, prot, flags, fd, offset);
}
