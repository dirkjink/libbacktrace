// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/testing/fuzz_alloc.h>

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>

#include <errno.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

// The blocks in use, in a list; the content follows the head.
struct block {
  struct block *next;
  struct block *previous;
  size_t size;
  max_align_t content[];
};

static struct block *blocks = NULL;
static size_t total_size = 0;

// An input may ask for any size; more than this fails like a system that is
// out of memory.
#define FUZZ_MAX_SIZE ((size_t)64 << 20)

static void *tracked_realloc(void *mem, size_t size);
static void tracked_free(void *mem);

static void *tracked_malloc(size_t size) { return tracked_realloc(NULL, size); }

// The code of the library with these functions.
#define malloc tracked_malloc
#define realloc tracked_realloc
#define free tracked_free
// NOLINTNEXTLINE(bugprone-suspicious-include)
#include <libstacktrail/alloc.c>
#undef malloc
#undef realloc
#undef free

static struct block *block_of(void *mem) {
  // The list never holds a block that was released.
  // NOLINTNEXTLINE(clang-analyzer-unix.Malloc)
  return (struct block *)((char *)mem - offsetof(struct block, content));
}

static void *tracked_realloc(void *mem, size_t size) {
  struct block *old = mem == NULL ? NULL : block_of(mem);
  const size_t old_size = old == NULL ? 0 : old->size;

  if (size > FUZZ_MAX_SIZE || total_size - old_size + size > FUZZ_MAX_SIZE) {
    errno = ENOMEM;
    return NULL;
  }
  struct block *block = malloc(sizeof(struct block) + size);
  if (block == NULL) {
    return NULL;
  }
  if (old != NULL) {
    memcpy(block->content, old->content, old_size < size ? old_size : size);
    tracked_free(mem);
  }
  block->size = size;
  block->previous = NULL;
  block->next = blocks;
  if (blocks != NULL) {
    blocks->previous = block;
  }
  blocks = block;
  total_size += size;
  return block->content;
}

static void tracked_free(void *mem) {
  if (mem == NULL) {
    return;
  }
  struct block *block = block_of(mem);
  if (block->previous != NULL) {
    block->previous->next = block->next;
  } else {
    blocks = block->next;
  }
  if (block->next != NULL) {
    block->next->previous = block->previous;
  }
  total_size -= block->size;
  free(block);
}

struct stacktrail_state *fuzz_state(void) {
  struct stacktrail_state *state = tracked_malloc(sizeof *state);
  if (state == NULL) {
    abort();
  }
  memset(state, 0, sizeof *state);
  return state;
}

void fuzz_ignore_error(void *data, const char *msg, int errnum) {
  (void)data;
  (void)msg;
  (void)errnum;
}

void fuzz_release_all(void) {
  while (blocks != NULL) {
    tracked_free(blocks->content);
  }
}

int fuzz_has_blocks(void) { return blocks != NULL; }
