// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libbacktrace/private/config.h>
#include <libbacktrace/private/internal.h>
#include <libbacktrace/testing/fuzz_alloc.h>

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// libFuzzer's entry point; the name is fixed by libFuzzer.
// NOLINTNEXTLINE(readability-identifier-naming)
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

static int ignore_frame(void *data, uintptr_t pc, const char *filename,
                        int lineno, const char *function) {
  size_t *length = data;
  (void)pc;
  (void)lineno;
  // Read the names: they point into the sections.
  *length += filename == NULL ? 0 : strlen(filename);
  *length += function == NULL ? 0 : strlen(function);
  return 0;
}

// The name is fixed by libFuzzer.
// NOLINTNEXTLINE(readability-identifier-naming)
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  // What is tested: the DWARF reader with arbitrary sections. The input
  //   starts with the length of each section in two bytes, in the order of
  //   enum dwarf_section, and a byte for the byte order; the contents follow.
  // Success criteria: reading the units and looking up some addresses ends,
  //   and stays inside the sections.
  // Why it matters: it runs inside a program that may be crashing already, on
  //   a file from outside; damaged debug information must not make it worse.
  enum { HEADER_SIZE = (2 * (int)DEBUG_MAX) + 1 };
  if (size < HEADER_SIZE) {
    return 0;
  }
  struct backtrace_state *state = fuzz_state();
  struct dwarf_sections sections = {0};
  unsigned char *copies[DEBUG_MAX] = {0};
  const uint8_t *content = data + HEADER_SIZE;
  size_t left = size - HEADER_SIZE;
  for (size_t i = 0; i < (size_t)DEBUG_MAX; ++i) {
    const size_t wanted =
        (size_t)data[2 * i] | ((size_t)data[(2 * i) + 1] << 8);
    const size_t length = wanted < left ? wanted : left;
    if (length > 0) {
      // A copy of the exact size, so that a read beyond it is noticed.
      copies[i] = malloc(length);
      if (copies[i] == NULL) {
        abort();
      }
      memcpy(copies[i], content, length);
    }
    sections.data[i] = copies[i];
    sections.size[i] = length;
    content += length;
    left -= length;
  }

  struct libbacktrace_base_address base_address;
  memset(&base_address, 0, sizeof base_address);
  fileline fileline_fn = NULL;
  if (backtrace_dwarf_add(state, base_address, &sections,
                          data[HEADER_SIZE - 1] & 1, NULL, fuzz_ignore_error,
                          NULL, &fileline_fn, NULL) &&
      fileline_fn != NULL) {
    size_t length = 0;
    for (uintptr_t pc = 0; pc < 0x80; pc += 5) {
      (void)fileline_fn(state, pc, ignore_frame, fuzz_ignore_error, &length);
    }
  }
  for (size_t i = 0; i < (size_t)DEBUG_MAX; ++i) {
    free(copies[i]);
  }
  fuzz_release_all();
  return 0;
}
