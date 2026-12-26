// SPDX-FileCopyrightText: 2018-2026 Free Software Foundation, Inc.
//
// SPDX-License-Identifier: BSD-3-Clause

// Memory allocation instrumented to fail when requested, for testing purposes.

// Include all the header files of alloc here, to make sure they're not
// processed when including alloc.c below, such that the redefinitions of malloc
// and realloc are only effective in alloc.c itself.

#include <libstacktrail/testing/instrumented_alloc.h>

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>

#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/types.h>

extern void *instrumented_malloc(size_t size);
extern void *instrumented_realloc(void *ptr, size_t size);
extern void instrumented_free(void *ptr);

#define malloc instrumented_malloc
#define realloc instrumented_realloc
#define free instrumented_free
// The same code with the functions replaced.
// NOLINTNEXTLINE(bugprone-suspicious-include)
#include <libstacktrail/alloc.c>
#undef malloc
#undef realloc
#undef free

static uint64_t nr_allocs = 0;
static uint64_t nr_live_allocs = 0;
static uint64_t fail_at_alloc = 0;
static int fail_once = 0;

// Whether this allocation fails.
static int fails(void) {
  if (!at_fail_alloc_p()) {
    return 0;
  }
  if (fail_once) {
    fail_at_alloc = 0;
  }
  // Like the real functions.
  errno = ENOMEM;
  return 1;
}

void *instrumented_malloc(size_t size) {
  void *res;

  if (fails()) {
    return NULL;
  }

  res = malloc(size);
  if (res != NULL) {
    nr_allocs++;
    nr_live_allocs++;
  }

  return res;
}

void *instrumented_realloc(void *ptr, size_t size) {
  const int is_new = ptr == NULL;
  void *res;

  if (fails()) {
    return NULL;
  }

  res = realloc(ptr, size);
  if (res != NULL) {
    nr_allocs++;
    if (is_new) {
      nr_live_allocs++;
    }
  }

  return res;
}

void instrumented_free(void *ptr) {
  if (ptr != NULL) {
    nr_live_allocs--;
  }
  free(ptr);
}

int at_fail_alloc_p(void) { return fail_at_alloc == nr_allocs + 1; }

uint64_t get_nr_allocs(void) { return nr_allocs; }

uint64_t get_nr_live_allocs(void) { return nr_live_allocs; }

void set_fail_at_alloc(uint64_t nr) {
  fail_at_alloc = nr;
  fail_once = 0;
}

void set_fail_only_at_alloc(uint64_t nr) {
  fail_at_alloc = nr;
  fail_once = 1;
}
