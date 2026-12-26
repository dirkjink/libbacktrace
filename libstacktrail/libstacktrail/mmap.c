// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Memory allocation with mmap or VirtualAlloc.

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>

#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <sys/types.h>

#ifdef USE_VIRTUAL_ALLOC
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif

#  ifndef NOMINMAX
#    define NOMINMAX
#  endif

#  include <windows.h>
#else
#  include <sys/mman.h>
#  include <unistd.h>
#endif

// Memory allocation on systems that provide anonymous mmap, and on Windows with
// VirtualAlloc, which does the same.  This permits the backtrace functions to
// be invoked from a signal handler, assuming that mmap is async-signal safe:
// they do not need the heap, which the program may have damaged or locked.

#ifdef USE_VIRTUAL_ALLOC

// For error messages.
#  define PAGES_FUNCTION "VirtualAlloc"

// Windows starts each allocation at a multiple of this, so a smaller one would
// waste addresses.  It has been the same on all versions of Windows.

static size_t page_size(void) { return 64 * (size_t)1024; }

// Return SIZE bytes in new pages, or NULL and set errno.  SIZE is a multiple of
// page_size.

static void *get_pages(size_t size) {
  void *pages =
      VirtualAlloc(NULL, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);

  if (pages == NULL) {
    errno = ENOMEM;
  }
  return pages;
}

// Give SIZE bytes at PAGES back to the system.  They can be a part of what
// get_pages returned.  Return whether that worked.  Windows can release the
// addresses only of a whole allocation, so here they stay in use.

static int release_pages(void *pages, size_t size) {
  return VirtualFree(pages, size, MEM_DECOMMIT) != 0;
}

// Give back all that one call of get_pages returned.

static void release_allocation(void *pages, size_t size ATTRIBUTE_UNUSED) {
  (void)VirtualFree(pages, 0, MEM_RELEASE);
}

#else  // !defined(USE_VIRTUAL_ALLOC)

#  define PAGES_FUNCTION "mmap"

#  if !HAVE_DECL_GETPAGESIZE
extern int getpagesize(void);
#  endif

#  ifndef MAP_ANONYMOUS
#    define MAP_ANONYMOUS MAP_ANON
#  endif

#  ifndef MAP_FAILED
#    define MAP_FAILED ((void *)-1)
#  endif

static size_t page_size(void) { return (size_t)getpagesize(); }

// Return SIZE bytes in new pages, or NULL and set errno.  SIZE is a multiple of
// page_size.

static void *get_pages(size_t size) {
  void *pages = mmap(NULL, size, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

  return pages == MAP_FAILED ? NULL : pages;
}

// Give SIZE bytes at PAGES back to the system.  They can be a part of what
// get_pages returned.  Return whether that worked.

static int release_pages(void *pages, size_t size) {
  return munmap(pages, size) == 0;
}

// Give back all that one call of get_pages returned.

static void release_allocation(void *pages, size_t size) {
  (void)munmap(pages, size);
}

#endif  // !defined(USE_VIRTUAL_ALLOC)

// A list of free memory blocks.

struct stacktrail_freelist_struct {
  // Next on list.
  struct stacktrail_freelist_struct *next;
  // Size of this block, including this structure.
  size_t size;
};

// The most blocks on the free list.
enum { FREELIST_MAX = 16 };

// Free memory allocated by stacktrail_alloc.

static void free_locked(struct stacktrail_state *state, void *addr,
                        size_t size) {
  // Just leak small blocks.  We don't have to be perfect.  Don't put
  // more than FREELIST_MAX entries on the free list, to avoid wasting
  // time searching when allocating a block.  If we have more, leak the
  // smallest entry.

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
    if (c >= FREELIST_MAX) {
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

// The start of the pages that a state with FILE_ONLY got from the system, and
// of those from stacktrail_reserve.  The memory for the callers begins
// BLOCK_HEAD_SIZE behind it, at a multiple of 8.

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

// Return whether MEM is in the memory of stacktrail_reserve.  STATE is not for
// a single file.

static int is_reserved(const struct stacktrail_state *state, const void *mem) {
  const struct stacktrail_block *block;

  for (block = stacktrail_atomic_load_pointer(&state->blocks); block != NULL;
       block = block->next) {
    if ((uintptr_t)mem - (uintptr_t)block < block->size) {
      return 1;
    }
  }
  return 0;
}

// Allocate memory like malloc.  If ERROR_CALLBACK is NULL, don't
// report an error.

void *stacktrail_alloc(struct stacktrail_state *state, size_t size,
                       stacktrail_error_callback error_callback, void *data) {
  void *ret;
  int locked;
  struct stacktrail_freelist_struct **pp;
  struct stacktrail_freelist_struct **best;
  size_t pagesize;
  size_t asksize = 0;
  size_t head;
  void *page;

  ret = NULL;

  // If we can acquire the lock, then see if there is space on the
  // free list.  If we can't acquire the lock, drop straight into
  // using new pages.  stacktrail_sync_lock_test_and_set returns the old state
  // of the lock, so we have acquired it if it returns 0.

  if (!state->threaded) {
    locked = 1;
  } else {
    locked = stacktrail_sync_lock_test_and_set(&state->lock_alloc, 1) == 0;
  }

  if (locked) {
    // Take the smallest block that fits, to keep a large one, such as that of
    // stacktrail_reserve, for a large request.
    best = NULL;
    for (pp = &state->freelist; *pp != NULL; pp = &(*pp)->next) {
      if ((*pp)->size >= size &&
          (best == NULL || (*pp)->size < (*best)->size)) {
        best = pp;
      }
    }
    if (best != NULL) {
      struct stacktrail_freelist_struct *p;

      p = *best;
      *best = p->next;

      // Round for alignment; we assume that no type we care about
      // is more than 8 bytes.
      size = (size + 7) & ~(size_t)7;
      if (size < p->size) {
        free_locked(state, (char *)p + size, p->size - size);
      }

      ret = (void *)p;
    }

    if (state->threaded) {
      stacktrail_sync_lock_release(&state->lock_alloc);
    }
  }

  if (ret == NULL) {
    // Allocate a new page.

    pagesize = page_size();
    head = state->file_only ? (size_t)BLOCK_HEAD_SIZE : 0;
    if (size > SIZE_MAX - head - (pagesize - 1)) {
      page = NULL;
      errno = ENOMEM;
    } else {
      asksize = (head + size + pagesize - 1) & ~(pagesize - 1);
      page = get_pages(asksize);
    }
    if (page == NULL) {
      if (error_callback) {
        error_callback(data, PAGES_FUNCTION, errno);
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
  // binary with lots of debug info.  Releasing it may cause us to
  // ask for memory again if there is also a large shared library; we
  // just live with that.  A state with FILE_ONLY gives back whole blocks, when
  // it is freed.  What was reserved stays.
  if (!state->file_only && size >= (size_t)16 * 4096 &&
      !is_reserved(state, mem)) {
    size_t pagesize;

    pagesize = page_size();
    if (((uintptr_t)mem & (pagesize - 1)) == 0 &&
        (size & (pagesize - 1)) == 0) {
      // If this fails for some reason, just add the block to
      // the freelist.
      if (release_pages(mem, size)) {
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
    free_locked(state, mem, size);

    if (state->threaded) {
      stacktrail_sync_lock_release(&state->lock_alloc);
    }
  }
}

// Put memory on the free list for later.

int stacktrail_reserve(struct stacktrail_state *state, size_t size,
                       stacktrail_error_callback error_callback, void *data) {
  const struct stacktrail_freelist_struct *p;
  size_t pagesize;
  size_t asksize;
  void *page;
  size_t large_enough;
  int found;

  if (error_callback == NULL) {
    error_callback = stacktrail_ignore_error;
  }
  if (state->file_only) {
    error_callback(data, "no reserve with a state for a single file", 0);
    return 0;
  }

  // Other threads hold the lock for a moment only.  A signal handler, which
  // could interrupt the one that holds it, must not call this function.
  while (state->threaded &&
         stacktrail_sync_lock_test_and_set(&state->lock_alloc, 1) != 0) {
  }
  found = 0;
  large_enough = 0;
  for (p = state->freelist; p != NULL && !found; p = p->next) {
    if (p->size >= size) {
      ++large_enough;
      found = is_reserved(state, p);
    }
  }
  // A full list of blocks that are all large enough is a reserve too.  It could
  // have no room for another block, which would be lost.
  found |= large_enough >= FREELIST_MAX;
  if (state->threaded) {
    stacktrail_sync_lock_release(&state->lock_alloc);
  }
  if (found) {
    return 1;
  }

  pagesize = page_size();
  if (size > SIZE_MAX - BLOCK_HEAD_SIZE - (pagesize - 1)) {
    error_callback(data, PAGES_FUNCTION, ENOMEM);
    return 0;
  }
  asksize = (BLOCK_HEAD_SIZE + size + pagesize - 1) & ~(pagesize - 1);
  page = get_pages(asksize);
  if (page == NULL) {
    error_callback(data, PAGES_FUNCTION, errno);
    return 0;
  }
  // Without this, many systems provide a page only when it is used.
  memset(page, 0, asksize);
  record_block(state, (struct stacktrail_block *)page, asksize);

  while (state->threaded &&
         stacktrail_sync_lock_test_and_set(&state->lock_alloc, 1) != 0) {
  }
  free_locked(state, (char *)page + BLOCK_HEAD_SIZE, asksize - BLOCK_HEAD_SIZE);
  if (state->threaded) {
    stacktrail_sync_lock_release(&state->lock_alloc);
  }
  return 1;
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

    pagesize = page_size();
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

  // An empty vector has no memory, and not even 0 may be added to NULL.
  if (vec->base == NULL) {
    vec->alc = 0;
    return 1;
  }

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
    release_allocation(block, block->size);
  }
}
