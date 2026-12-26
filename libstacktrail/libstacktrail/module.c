// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// The module of an address: the program or the shared library that it is in.
//
// The readers record the modules while they read them.  A lookup must not wait
// for the lock of the dynamic linker, which the thread that a signal handler
// has interrupted can hold.

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>

#include <stddef.h>
#include <stdint.h>
#include <string.h>

// A part of a module that is contiguous in memory.  On macOS, the parts of a
// system library are far apart, with other libraries in between.

struct module_segment {
  struct stacktrail_list_entry link;
  const char *filename;
  // NULL if the platform does not look whether the module is still there.
  struct stacktrail_loaded *loaded;
  // The address in memory.
  uintptr_t start;
  uintptr_t size;
  // The address in the file.
  uintptr_t file_address;
};

const char *stacktrail_module_name(struct stacktrail_state *state,
                                   const char *name,
                                   stacktrail_error_callback error_callback,
                                   void *data) {
  const size_t size = strlen(name) + 1;
  char *copy = stacktrail_alloc(state, size, error_callback, data);

  if (copy != NULL) {
    memcpy(copy, name, size);
  }
  return copy;
}

int stacktrail_add_segment(struct stacktrail_state *state, const char *filename,
                           struct stacktrail_loaded *loaded, uintptr_t start,
                           uintptr_t size, uintptr_t file_address,
                           stacktrail_error_callback error_callback,
                           void *data) {
  struct module_segment *segment =
      stacktrail_alloc(state, sizeof *segment, error_callback, data);

  if (segment == NULL) {
    return 0;
  }
  memset(segment, 0, sizeof *segment);
  segment->filename = filename;
  segment->loaded = loaded;
  segment->start = start;
  segment->size = size;
  segment->file_address = file_address;
  stacktrail_list_append(state, &state->modules, &segment->link);
  return 1;
}

// Return the segment with ADDR, or NULL.

static const struct module_segment *find_segment(struct stacktrail_state *state,
                                                 uintptr_t addr) {
  const struct module_segment *found = NULL;
  struct stacktrail_list_entry *entry;

  for (entry = stacktrail_list_load(state, &state->modules); entry != NULL;
       entry = stacktrail_list_load(state, &entry->next)) {
    const struct module_segment *segment = (const struct module_segment *)entry;

    // The last one counts: it can be at the address of an unloaded one.
    if (addr >= segment->start && addr - segment->start < segment->size &&
        (segment->loaded == NULL ||
         !stacktrail_is_unloaded(&segment->loaded->unloaded))) {
      found = segment;
    }
  }
  return found;
}

static int is_same(const struct stacktrail_loaded *loaded, const char *name,
                   uintptr_t base) {
  return loaded->base == base && strcmp(loaded->name, name) == 0;
}

struct stacktrail_loaded *stacktrail_loaded_at(struct stacktrail_state *state,
                                               uintptr_t addr) {
  const struct module_segment *segment = find_segment(state, addr);

  return segment == NULL ? NULL : segment->loaded;
}

struct stacktrail_loaded *stacktrail_find_loaded(struct stacktrail_state *state,
                                                 const char *name,
                                                 uintptr_t base) {
  struct stacktrail_list_entry *entry;

  for (entry = stacktrail_list_load(state, &state->modules); entry != NULL;
       entry = stacktrail_list_load(state, &entry->next)) {
    struct stacktrail_loaded *loaded = ((struct module_segment *)entry)->loaded;

    if (loaded != NULL && is_same(loaded, name, base) &&
        !stacktrail_atomic_load_int(&loaded->is_incomplete)) {
      return loaded;
    }
  }
  return NULL;
}

void stacktrail_replace_loaded(struct stacktrail_state *state, const char *name,
                               uintptr_t base, struct stacktrail_loaded *loaded,
                               uintptr_t start, uintptr_t size) {
  struct stacktrail_list_entry *entry;

  for (entry = stacktrail_list_load(state, &state->modules); entry != NULL;
       entry = stacktrail_list_load(state, &entry->next)) {
    const struct module_segment *segment = (const struct module_segment *)entry;
    struct stacktrail_loaded *const other = segment->loaded;

    if (other == NULL || other == loaded || segment->start >= start + size ||
        start >= segment->start + segment->size) {
      continue;
    }
    // Another thread can have recorded the same module.
    if (!is_same(other, name, base) ||
        (loaded != NULL && stacktrail_atomic_load_int(&other->is_incomplete))) {
      stacktrail_atomic_store_int(&other->unloaded, 1);
    }
  }
  if (loaded != NULL) {
    stacktrail_atomic_store_int(&loaded->unloaded, 0);
  }
}

void stacktrail_find_module(struct stacktrail_state *state, uintptr_t addr,
                            stacktrail_module_callback callback, void *data) {
  const struct module_segment *found;

  stacktrail_update_modules(state, addr);
  found = find_segment(state, addr);
  if (found == NULL) {
    callback(data, addr, NULL, 0);
  } else {
    callback(data, addr, found->filename,
             addr - found->start + found->file_address);
  }
}
