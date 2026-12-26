// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Memory allocation with mmap.

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>

#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <unistd.h>

#if !HAVE_DECL_GETPAGESIZE
extern int getpagesize(void);
#endif

// Memory allocation on systems that provide anonymous mmap.  This
// permits the backtrace functions to be invoked from a signal
// handler, assuming that mmap is async-signal safe.

#ifndef MAP_ANONYMOUS
#  define MAP_ANONYMOUS MAP_ANON
#endif

#ifndef MAP_FAILED
#  define MAP_FAILED ((void *)-1)
#endif

// A list of free memory blocks.

struct stacktrail_freelist_struct {
  // Next on list.
  struct stacktrail_freelist_struct *next;
  // Size of this block, including this structure.
  size_t size;
};

// Free memory allocated by stacktrail_alloc.

static void stacktrail_free_locked(struct stacktrail_state *state, void *addr,
                                   size_t size) {
  // Just leak small blocks.  We don't have to be perfect.  Don't put
  // more than 16 entries on the free list, to avoid wasting time
  // searching when allocating a block.  If we have more than 16
  // entries, leak the smallest entry.

  if (size >= sizeof(struct stacktrail_freelist_struct)) {
    size_t c;
    struct stacktrail_freelist_struct **ppsmall;
    struct stacktrail_freelist_struct **pp;
    struct stacktrail_freelist_struct *p;

    c = 0;
    ppsmall = NULL;
    for (pp = &state->freelist; *pp != NULL; pp = &(*pp)->next) {
      if (ppsmall == NULL || (*pp)->size < (*ppsmall)->size) {
        ppsmall = pp;
      }
      ++c;
    }
    if (c >= 16) {
      if (size <= (*ppsmall)->size) {
        return;
      }
      *ppsmall = (*ppsmall)->next;
    }

    p = (struct stacktrail_freelist_struct *)addr;
    p->next = state->freelist;
    p->size = size;
    state->freelist = p;
  }
}

// The start of the pages that a state with FILE_ONLY got from the system.  The
// memory for the callers begins BLOCK_HEAD_SIZE behind it, at a multiple of 8.

struct stacktrail_block {
  struct stacktrail_block *next;
  size_t size;
};

enum { BLOCK_HEAD_SIZE = (sizeof(struct stacktrail_block) + 7) / 8 * 8 };

static void record_block(struct stacktrail_state *state,
                         struct stacktrail_block *block, size_t size) {
  block->size = size;
  do {
    block->next = stacktrail_atomic_load_pointer(&state->blocks);
  } while (!stacktrail_sync_bool_compare_and_swap(&state->blocks, block->next,
                                                  block));
}

// Allocate memory like malloc.  If ERROR_CALLBACK is NULL, don't
// report an error.

void *stacktrail_alloc(struct stacktrail_state *state, size_t size,
                       stacktrail_error_callback error_callback, void *data) {
  void *ret;
  int locked;
  struct stacktrail_freelist_struct **pp;
  size_t pagesize;
  size_t asksize = 0;
  size_t head;
  void *page;

  ret = NULL;

  // If we can acquire the lock, then see if there is space on the
  // free list.  If we can't acquire the lock, drop straight into
  // using mmap.  stacktrail_sync_lock_test_and_set returns the old state of
  // the lock, so we have acquired it if it returns 0.

  if (!state->threaded) {
    locked = 1;
  } else {
    locked = stacktrail_sync_lock_test_and_set(&state->lock_alloc, 1) == 0;
  }

  if (locked) {
    for (pp = &state->freelist; *pp != NULL; pp = &(*pp)->next) {
      if ((*pp)->size >= size) {
        struct stacktrail_freelist_struct *p;

        p = *pp;
        *pp = p->next;

        // Round for alignment; we assume that no type we care about
        // is more than 8 bytes.
        size = (size + 7) & ~(size_t)7;
        if (size < p->size) {
          stacktrail_free_locked(state, (char *)p + size, p->size - size);
        }

        ret = (void *)p;

        break;
      }
    }

    if (state->threaded) {
      stacktrail_sync_lock_release(&state->lock_alloc);
    }
  }

  if (ret == NULL) {
    // Allocate a new page.

    pagesize = (size_t)getpagesize();
    head = state->file_only ? (size_t)BLOCK_HEAD_SIZE : 0;
    if (size > SIZE_MAX - head - (pagesize - 1)) {
      page = MAP_FAILED;
      errno = ENOMEM;
    } else {
      asksize = (head + size + pagesize - 1) & ~(pagesize - 1);
      page = mmap(NULL, asksize, PROT_READ | PROT_WRITE,
                  MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    }
    if (page == MAP_FAILED) {
      if (error_callback) {
        error_callback(data, "mmap", errno);
      }
    } else {
      if (state->file_only) {
        record_block(state, (struct stacktrail_block *)page, asksize);
        page = (char *)page + head;
        asksize -= head;
      }
      size = (size + 7) & ~(size_t)7;
      if (size < asksize) {
        stacktrail_free(state, (char *)page + size, asksize - size,
                        error_callback, data);
      }

      ret = page;
    }
  }

  return ret;
}

// Free memory allocated by stacktrail_alloc.

void stacktrail_free(struct stacktrail_state *state, void *mem, size_t size,
                     stacktrail_error_callback error_callback ATTRIBUTE_UNUSED,
                     void *data ATTRIBUTE_UNUSED) {
  int locked;

  // Like free, accept a NULL pointer.  After a failed allocation
  // callers may free an array that was never allocated.
  if (mem == NULL) {
    return;
  }

  // If we are freeing a large aligned block, just release it back to
  // the system.  This case arises when growing a vector for a large
  // binary with lots of debug info.  Calling munmap here may cause us
  // to call mmap again if there is also a large shared library; we
  // just live with that.  A state with FILE_ONLY gives back whole blocks, when
  // it is freed.
  if (!state->file_only && size >= (size_t)16 * 4096) {
    size_t pagesize;

    pagesize = (size_t)getpagesize();
    if (((uintptr_t)mem & (pagesize - 1)) == 0 &&
        (size & (pagesize - 1)) == 0) {
      // If munmap fails for some reason, just add the block to
      // the freelist.
      if (munmap(mem, size) == 0) {
        return;
      }
    }
  }

  // If we can acquire the lock, add the new space to the free list.
  // If we can't acquire the lock, just leak the memory.
  // stacktrail_sync_lock_test_and_set returns the old state of the lock, so we
  // have acquired it if it returns 0.

  if (!state->threaded) {
    locked = 1;
  } else {
    locked = stacktrail_sync_lock_test_and_set(&state->lock_alloc, 1) == 0;
  }

  if (locked) {
    stacktrail_free_locked(state, mem, size);

    if (state->threaded) {
      stacktrail_sync_lock_release(&state->lock_alloc);
    }
  }
}

// Grow VEC by SIZE bytes.

void *stacktrail_vector_grow(struct stacktrail_state *state,
                             struct stacktrail_vector *vec, size_t size,
                             stacktrail_error_callback error_callback,
                             void *data) {
  void *ret;

  if (size > vec->alc) {
    size_t pagesize;
    size_t alc;
    void *base;

    pagesize = (size_t)getpagesize();
    alc = vec->size + size;
    if (vec->size == 0) {
      alc = 16 * size;
    } else if (alc < pagesize) {
      alc *= 2;
      if (alc > pagesize) {
        alc = pagesize;
      }
    } else {
      alc *= 2;
      alc = (alc + pagesize - 1) & ~(pagesize - 1);
    }
    base = stacktrail_alloc(state, alc, error_callback, data);
    if (base == NULL) {
      return NULL;
    }
    if (vec->base != NULL) {
      memcpy(base, vec->base, vec->size);
      stacktrail_free(state, vec->base, vec->size + vec->alc, error_callback,
                      data);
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

void *stacktrail_vector_finish(struct stacktrail_state *state ATTRIBUTE_UNUSED,
                               struct stacktrail_vector *vec,
                               stacktrail_error_callback error_callback
                                   ATTRIBUTE_UNUSED,
                               void *data ATTRIBUTE_UNUSED) {
  void *ret;

  ret = vec->base;
  vec->base = (char *)vec->base + vec->size;
  vec->size = 0;
  return ret;
}

// Release any extra space allocated for VEC.

int stacktrail_vector_release(struct stacktrail_state *state,
                              struct stacktrail_vector *vec,
                              stacktrail_error_callback error_callback,
                              void *data) {
  size_t size;
  size_t alc;
  size_t aligned;

  // Make sure that the block that we free is aligned on an 8-byte
  // boundary.
  size = vec->size;
  alc = vec->alc;
  aligned = (size + 7) & ~(size_t)7;
  alc -= aligned - size;

  stacktrail_free(state, (char *)vec->base + aligned, alc, error_callback,
                  data);
  vec->alc = 0;
  if (vec->size == 0) {
    vec->base = NULL;
  }
  return 1;
}

// Free all memory of STATE.  STATE is in one of the blocks.

void stacktrail_free_all(struct stacktrail_state *state) {
  struct stacktrail_block *block;
  struct stacktrail_block *next;

  for (block = state->blocks; block != NULL; block = next) {
    next = block->next;
    (void)munmap(block, block->size);
  }
}
