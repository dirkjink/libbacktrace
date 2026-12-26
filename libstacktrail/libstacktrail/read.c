// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// File views without mmap.

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>

#include <errno.h>
#include <stdint.h>
#include <sys/types.h>
#include <unistd.h>

// This file implements file views when mmap is not available.

// Create a view of SIZE bytes from DESCRIPTOR at OFFSET.

int stacktrail_get_view(struct stacktrail_state *state, int descriptor,
                        off_t offset, uint64_t size,
                        stacktrail_error_callback error_callback, void *data,
                        struct stacktrail_view *view) {
  uint64_t got;
  ssize_t r;

  if ((uint64_t)(size_t)size != size) {
    error_callback(data, "file size too large", 0);
    return 0;
  }

  if (lseek(descriptor, offset, SEEK_SET) < 0) {
    error_callback(data, "lseek", errno);
    return 0;
  }

  // An allocation of nothing fails on some systems.
  if (size == 0) {
    view->data = "";
    view->base = NULL;
    view->len = 0;
    return 1;
  }

  view->base = stacktrail_alloc(state, size, error_callback, data);
  if (view->base == NULL) {
    return 0;
  }
  view->data = view->base;
  view->len = size;

  got = 0;
  while (got < size) {
    r = read(descriptor, (char *)view->base + got, size - got);
    if (r < 0) {
      if (errno == EINTR) {
        continue;
      }
      error_callback(data, "read", errno);
      stacktrail_free(state, view->base, size, error_callback, data);
      return 0;
    }
    if (r == 0) {
      break;
    }
    got += (uint64_t)r;
  }

  if (got < size) {
    error_callback(data, "file too short", 0);
    stacktrail_free(state, view->base, size, error_callback, data);
    return 0;
  }

  return 1;
}

// Release a view read by stacktrail_get_view.

void stacktrail_release_view(struct stacktrail_state *state,
                             struct stacktrail_view *view,
                             stacktrail_error_callback error_callback,
                             void *data) {
  if (view->len != 0) {
    stacktrail_free(state, view->base, view->len, error_callback, data);
  }
  view->data = NULL;
  view->base = NULL;
}

// The views are memory of STATE, which stacktrail_free_all frees.

void stacktrail_release_all_views(
    struct stacktrail_state *state ATTRIBUTE_UNUSED) {}
