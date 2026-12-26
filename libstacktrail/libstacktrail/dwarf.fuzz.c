// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/testing/fuzz_alloc.h>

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

// The input that is not used yet.
struct input {
  const uint8_t *data;
  size_t size;
};

enum { LENGTHS_SIZE = 2 * (int)DEBUG_MAX };

// Fill SECTIONS with copies of the exact size, so that a read beyond them is
// noticed. LENGTHS has two bytes for each; INPUT has the contents.
static void take_sections(struct input *input, const uint8_t *lengths,
                          unsigned char *copies[DEBUG_MAX],
                          struct dwarf_sections *sections) {
  for (size_t i = 0; i < (size_t)DEBUG_MAX; ++i) {
    const size_t wanted =
        (size_t)lengths[2 * i] | ((size_t)lengths[(2 * i) + 1] << 8);
    const size_t length = wanted < input->size ? wanted : input->size;
    if (length > 0) {
      copies[i] = malloc(length);
      if (copies[i] == NULL) {
        abort();
      }
      memcpy(copies[i], input->data, length);
    }
    sections->data[i] = copies[i];
    sections->size[i] = length;
    input->data += length;
    input->size -= length;
  }
}

// The name is fixed by libFuzzer.
// NOLINTNEXTLINE(readability-identifier-naming)
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  // What is tested: the DWARF reader with arbitrary sections. The input
  //   starts with the length of each section in two bytes, in the order of
  //   enum dwarf_section, and a byte of flags: 1 for big endian, 2 for a
  //   common debug file; the contents follow, then the lengths and contents
  //   of the common debug file.
  // Success criteria: reading the units and looking up some addresses ends,
  //   and stays inside the sections.
  // Why it matters: it runs inside a program that may be crashing already, on
  //   a file from outside; damaged debug information must not make it worse.
  enum { HEADER_SIZE = LENGTHS_SIZE + 1 };
  if (size < HEADER_SIZE) {
    return 0;
  }
  struct stacktrail_state *state = fuzz_state();
  struct dwarf_sections sections = {0};
  struct dwarf_sections alternate = {0};
  unsigned char *copies[DEBUG_MAX] = {0};
  unsigned char *alternate_copies[DEBUG_MAX] = {0};
  struct input input = {data + HEADER_SIZE, size - HEADER_SIZE};
  const int is_big = data[LENGTHS_SIZE] & 1;
  struct dwarf_data *alternate_data = NULL;
  struct stacktrail_base_address base_address;
  memset(&base_address, 0, sizeof base_address);
  fileline fileline_fn = NULL;

  take_sections(&input, data, copies, &sections);
  int is_read = 1;
  if ((data[LENGTHS_SIZE] & 2) != 0 && input.size >= LENGTHS_SIZE) {
    const uint8_t *lengths = input.data;
    input.data += LENGTHS_SIZE;
    input.size -= LENGTHS_SIZE;
    take_sections(&input, lengths, alternate_copies, &alternate);
    is_read = stacktrail_dwarf_add(state, base_address, &alternate, is_big,
                                   NULL, fuzz_ignore_error, NULL, &fileline_fn,
                                   &alternate_data);
  }
  if (is_read &&
      stacktrail_dwarf_add(state, base_address, &sections, is_big,
                           alternate_data, fuzz_ignore_error, NULL,
                           &fileline_fn, NULL) &&
      fileline_fn != NULL) {
    size_t length = 0;
    for (uintptr_t pc = 0; pc < 0x80; pc += 5) {
      (void)fileline_fn(state, pc, ignore_frame, fuzz_ignore_error, &length);
    }
  }
  for (size_t i = 0; i < (size_t)DEBUG_MAX; ++i) {
    free(copies[i]);
    free(alternate_copies[i]);
  }
  fuzz_release_all();
  return 0;
}
