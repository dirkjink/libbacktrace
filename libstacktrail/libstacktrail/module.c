// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// The module of an address: the program or the shared library that it is in.
//
// The readers record the modules while they read them.  So a lookup asks
// neither the system nor the dynamic linker, whose lock a signal handler must
// not wait for.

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

void stacktrail_add_segment(struct stacktrail_state *state,
                            const char *filename, uintptr_t start,
                            uintptr_t size, uintptr_t file_address,
                            stacktrail_error_callback error_callback,
                            void *data) {
  struct module_segment *segment =
      stacktrail_alloc(state, sizeof *segment, error_callback, data);

  if (segment == NULL) {
    return;
  }
  memset(segment, 0, sizeof *segment);
  segment->filename = filename;
  segment->start = start;
  segment->size = size;
  segment->file_address = file_address;
  stacktrail_list_append(state, &state->modules, &segment->link);
}

void stacktrail_find_module(struct stacktrail_state *state, uintptr_t addr,
                            stacktrail_module_callback callback, void *data) {
  const struct module_segment *found = NULL;
  struct stacktrail_list_entry *entry;

  stacktrail_update_modules(state);
  for (entry = stacktrail_list_load(state, &state->modules); entry != NULL;
       entry = stacktrail_list_load(state, &entry->next)) {
    const struct module_segment *segment = (const struct module_segment *)entry;

    // The last one counts: it can be at the address of an unloaded one.
    if (addr >= segment->start && addr - segment->start < segment->size) {
      found = segment;
    }
  }

  if (found == NULL) {
    callback(data, addr, NULL, 0);
  } else {
    callback(data, addr, found->filename,
             addr - found->start + found->file_address);
  }
}
