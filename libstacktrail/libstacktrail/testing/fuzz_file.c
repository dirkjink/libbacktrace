// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/testing/fuzz_file.h>

#include <libstacktrail/stacktrail.h>
#include <libstacktrail/testing/fuzz_alloc.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// A file that has no name any more after the program has ended.
static char file_name[] = "/tmp/libstacktrail-fuzz-XXXXXX";
static int file = -1;

static void remove_file(void) { (void)unlink(file_name); }

static void write_file(const uint8_t *data, size_t size) {
  if (file < 0) {
    file = mkstemp(file_name);
    if (file < 0 || atexit(remove_file) != 0) {
      perror(file_name);
      abort();
    }
  }
  if (ftruncate(file, 0) != 0 || pwrite(file, data, size, 0) != (ssize_t)size) {
    perror(file_name);
    abort();
  }
}

static int on_frame(void *data, uintptr_t pc, const char *filename, int lineno,
                    const char *function) {
  size_t *length = data;
  (void)pc;
  (void)lineno;
  // Read the names: they can point into the file.
  *length += filename == NULL ? 0 : strlen(filename);
  *length += function == NULL ? 0 : strlen(function);
  return 0;
}

static void on_symbol(void *data, uintptr_t pc, const char *name,
                      uintptr_t value, uintptr_t size) {
  size_t *length = data;
  (void)pc;
  (void)value;
  (void)size;
  *length += name == NULL ? 0 : strlen(name);
}

void fuzz_file(const uint8_t *data, size_t size) {
  enum { ADDRESS_SIZE = 8 };
  uint64_t address = 0;
  size_t length = 0;
  if (size < ADDRESS_SIZE) {
    return;
  }
  for (size_t i = 0; i < ADDRESS_SIZE; ++i) {
    address |= (uint64_t)data[i] << (8 * i);
  }
  write_file(data + ADDRESS_SIZE, size - ADDRESS_SIZE);

  struct stacktrail_state *state = stacktrail_create_state(
      file_name, STACKTRAIL_FLAG_FILE_ONLY, fuzz_ignore_error, NULL);
  if (state == NULL) {
    abort();
  }
  (void)stacktrail_pcinfo(state, (uintptr_t)address, on_frame,
                          fuzz_ignore_error, &length);
  (void)stacktrail_syminfo(state, (uintptr_t)address, on_symbol,
                           fuzz_ignore_error, &length);
  stacktrail_free_state(state, fuzz_ignore_error, NULL);
  if (fuzz_has_blocks()) {
    (void)fprintf(stderr, "a freed state has left memory\n");
    abort();
  }
}
