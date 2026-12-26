// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// File views using mmap.

#include <libbacktrace/backtrace.h>
#include <libbacktrace/private/config.h>
#include <libbacktrace/private/internal.h>

#include <errno.h>
#include <stdint.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#if !HAVE_DECL_GETPAGESIZE
extern int getpagesize(void);
#endif

#ifndef MAP_FAILED
#  define MAP_FAILED ((void *)-1)
#endif

// This file implements file views when mmap is available; mmap.c implements
// memory allocation.

// Create a view of SIZE bytes from DESCRIPTOR at OFFSET.

// A view of a state with FILE_ONLY.  The record stays when the view is
// released; its base is NULL then.

struct backtrace_view_record {
  struct backtrace_view_record *next;
  void *base;
  size_t len;
};

int backtrace_get_view(struct backtrace_state *state, int descriptor,
                       off_t offset, uint64_t size,
                       backtrace_error_callback error_callback, void *data,
                       struct backtrace_view *view) {
  struct stat st;
  size_t pagesize;
  unsigned int inpage;
  off_t pageoff;
  void *map;

  pagesize = (size_t)getpagesize();
  inpage = (unsigned int)((size_t)offset % pagesize);

  // The size must also fit when it is rounded to whole pages below.
  if (size > SIZE_MAX - inpage - (pagesize - 1)) {
    error_callback(data, "file size too large", 0);
    return 0;
  }

  // mmap accepts a range beyond the end of the file, and the first
  // read of those bytes then raises SIGBUS.  A truncated file reaches
  // that point easily: the dynamic loader only needs the PT_LOAD
  // segments at the front of a shared library, so a half-copied one
  // still loads, with its section headers and debug sections beyond
  // the end of the file.  Refuse such a range here, as read.c does.
  if (fstat(descriptor, &st) < 0) {
    error_callback(data, "fstat", errno);
    return 0;
  }
  if ((uint64_t)offset > (uint64_t)st.st_size ||
      size > (uint64_t)st.st_size - (uint64_t)offset) {
    error_callback(data, "file too short", 0);
    return 0;
  }

  // mmap refuses the length 0, but a file may have an empty table.
  if (size == 0) {
    view->data = "";
    view->base = NULL;
    view->len = 0;
    return 1;
  }

  pageoff = offset - inpage;

  size += inpage;
  size = (size + (pagesize - 1)) & ~(pagesize - 1);

  map = mmap(NULL, size, PROT_READ, MAP_PRIVATE, descriptor, pageoff);
  if (map == MAP_FAILED) {
    error_callback(data, "mmap", errno);
    return 0;
  }

  if (state->file_only) {
    struct backtrace_view_record *record;

    record = ((struct backtrace_view_record *)backtrace_alloc(
        state, sizeof *record, error_callback, data));
    if (record == NULL) {
      (void)munmap(map, size);
      return 0;
    }
    record->base = map;
    record->len = size;
    do {
      record->next = backtrace_atomic_load_pointer(&state->views);
    } while (!backtrace_sync_bool_compare_and_swap(&state->views, record->next,
                                                   record));
  }

  view->data = (char *)map + inpage;
  view->base = map;
  view->len = size;

  return 1;
}

// Release a view read by backtrace_get_view.

void backtrace_release_view(struct backtrace_state *state,
                            struct backtrace_view *view,
                            backtrace_error_callback error_callback,
                            void *data) {
  struct backtrace_view_record *record;

  if (view->len == 0) {
    return;
  }

  // Before the address is free for a view of another thread.
  for (record = backtrace_atomic_load_pointer(&state->views); record != NULL;
       record = record->next) {
    if (backtrace_atomic_load_pointer(&record->base) == view->base) {
      backtrace_atomic_store_pointer(&record->base, NULL);
      break;
    }
  }

  if (munmap(view->base, view->len) < 0) {
    error_callback(data, "munmap", errno);
  }
}

// Release all views of STATE.

void backtrace_release_all_views(struct backtrace_state *state) {
  const struct backtrace_view_record *record;

  for (record = state->views; record != NULL; record = record->next) {
    if (record->base != NULL) {
      (void)munmap(record->base, record->len);
    }
  }
}
