// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Memory allocation without mmap.

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/types.h>

// Allocation routines to use on systems that support neither anonymous
// mmap nor VirtualAlloc.  This implementation just uses malloc, which means
// that the backtrace functions may not be safely invoked from a signal handler.

// The head of a block of a state with FILE_ONLY, whose blocks are in a list.
// The content follows it.

struct stacktrail_block {
  struct stacktrail_block *next;
  struct stacktrail_block *previous;
  max_align_t content[];
};

static struct stacktrail_block *head_of(void *mem) {
  return (
      struct stacktrail_block *)((char *)mem -
                                 offsetof(struct stacktrail_block, content));
}

// Several threads can use the list.  They hold the lock only for a moment, and
// malloc waits in the same way.

static void lock_blocks(struct stacktrail_state *state) {
  while (state->threaded &&
         stacktrail_sync_lock_test_and_set(&state->lock_alloc, 1) != 0) {
  }
}

static void unlock_blocks(struct stacktrail_state *state) {
  if (state->threaded) {
    stacktrail_sync_lock_release(&state->lock_alloc);
  }
}

static void link_block(struct stacktrail_state *state,
                       struct stacktrail_block *block) {
  lock_blocks(state);
  block->previous = NULL;
  block->next = state->blocks;
  if (block->next != NULL) {
    block->next->previous = block;
  }
  state->blocks = block;
  unlock_blocks(state);
}

static void unlink_block(struct stacktrail_state *state,
                         struct stacktrail_block *block) {
  lock_blocks(state);
  if (block->previous != NULL) {
    block->previous->next = block->next;
  } else {
    state->blocks = block->next;
  }
  if (block->next != NULL) {
    block->next->previous = block->previous;
  }
  unlock_blocks(state);
}

// The functions of the C library, for a block of STATE.

static void *block_realloc(struct stacktrail_state *state, void *mem,
                           size_t size) {
  struct stacktrail_block *old;
  struct stacktrail_block *block;

  if (!state->file_only) {
    return realloc(mem, size);
  }
  if (size > SIZE_MAX - sizeof *block) {
    errno = ENOMEM;
    return NULL;
  }
  old = NULL;
  if (mem != NULL) {
    old = head_of(mem);
    unlink_block(state, old);
  }
  block = realloc(old, sizeof *block + size);
  if (block == NULL) {
    // The old block is still valid.
    if (old != NULL) {
      link_block(state, old);
    }
    return NULL;
  }
  link_block(state, block);
  return block->content;
}

static void *block_alloc(struct stacktrail_state *state, size_t size) {
  struct stacktrail_block *block;

  if (!state->file_only) {
    return malloc(size);
  }
  if (size > SIZE_MAX - sizeof *block) {
    errno = ENOMEM;
    return NULL;
  }
  block = malloc(sizeof *block + size);
  if (block == NULL) {
    return NULL;
  }
  link_block(state, block);
  return block->content;
}

static void block_free(struct stacktrail_state *state, void *mem) {
  if (!state->file_only) {
    free(mem);
  } else if (mem != NULL) {
    unlink_block(state, head_of(mem));
    free(head_of(mem));
  }
}

// Allocate memory like malloc.  If ERROR_CALLBACK is NULL, don't
// report an error.

void *stacktrail_alloc(struct stacktrail_state *state, size_t size,
                       stacktrail_error_callback error_callback, void *data) {
  void *ret;

  ret = block_alloc(state, size);
  if (ret == NULL) {
    if (error_callback) {
      error_callback(data, "malloc", errno);
    }
  }
  return ret;
}

// Free memory.

void stacktrail_free(struct stacktrail_state *state, void *mem,
                     size_t size ATTRIBUTE_UNUSED,
                     stacktrail_error_callback error_callback ATTRIBUTE_UNUSED,
                     void *data ATTRIBUTE_UNUSED) {
  block_free(state, mem);
}

// Grow VEC by SIZE bytes.

void *stacktrail_vector_grow(struct stacktrail_state *state,
                             struct stacktrail_vector *vec, size_t size,
                             stacktrail_error_callback error_callback,
                             void *data) {
  void *ret;

  if (size > vec->alc) {
    size_t alc;
    void *base;

    if (vec->size == 0) {
      alc = 32 * size;
    } else if (vec->size >= 4096) {
      alc = vec->size + 4096;
    } else {
      alc = 2 * vec->size;
    }

    if (alc < vec->size + size) {
      alc = vec->size + size;
    }

    base = block_realloc(state, vec->base, alc);
    if (base == NULL) {
      error_callback(data, "realloc", errno);
      return NULL;
    }

    vec->base = base;
    vec->alc = alc - vec->size;
  }

  ret = (char *)vec->base + vec->size;
  vec->size += size;
  vec->alc -= size;
  return ret;
}

// Finish the current allocation on VEC.

void *stacktrail_vector_finish(struct stacktrail_state *state,
                               struct stacktrail_vector *vec,
                               stacktrail_error_callback error_callback,
                               void *data) {
  void *ret;

  // With this allocator we call realloc in stacktrail_vector_grow,
  // which means we can't easily reuse the memory here.  So just
  // release it.
  if (!stacktrail_vector_release(state, vec, error_callback, data)) {
    return NULL;
  }
  ret = vec->base;
  vec->base = NULL;
  vec->size = 0;
  vec->alc = 0;
  return ret;
}

// Release any extra space allocated for VEC.

int stacktrail_vector_release(struct stacktrail_state *state,
                              struct stacktrail_vector *vec,
                              stacktrail_error_callback error_callback,
                              void *data) {
  void *base;

  vec->alc = 0;

  if (vec->size == 0) {
    // As of C17, realloc with size 0 is marked as an obsolescent feature, use
    // free instead.
    block_free(state, vec->base);
    vec->base = NULL;
    return 1;
  }

  base = block_realloc(state, vec->base, vec->size);
  if (base == NULL) {
    // The old block is still valid and stays with VEC.
    error_callback(data, "realloc", errno);
    return 0;
  }
  vec->base = base;

  return 1;
}

// malloc has no memory that is set aside for one caller.

int stacktrail_reserve(struct stacktrail_state *state ATTRIBUTE_UNUSED,
                       size_t size ATTRIBUTE_UNUSED,
                       stacktrail_error_callback error_callback, void *data) {
  if (error_callback != NULL) {
    error_callback(data, "no reserve: the memory comes from malloc", 0);
  }
  return 0;
}

// Free all memory of STATE.  STATE is in one of the blocks.

void stacktrail_free_all(struct stacktrail_state *state) {
  struct stacktrail_block *block;
  struct stacktrail_block *next;

  for (block = state->blocks; block != NULL; block = next) {
    next = block->next;
    free(block);
  }
}
