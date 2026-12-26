// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/elf_decompress.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/testing/fuzz_alloc.h>

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// libFuzzer's entry point; the name is fixed by libFuzzer.
// NOLINTNEXTLINE(readability-identifier-naming)
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

// The name is fixed by libFuzzer.
// NOLINTNEXTLINE(readability-identifier-naming)
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  // What is tested: the inflate decompressor of elf_decompress.c with arbitrary
  // bytes,
  //   as the content of a section compressed with zlib-gnu.
  // Success criteria: it ends, reads and writes inside its buffers, and on
  //   success gives a buffer whose every byte can be read.
  // Why it matters: it runs inside a program that may be crashing already, on
  //   a file from outside; damaged debug information must not make it worse.
  unsigned char *output = NULL;
  size_t output_size = 0;

  if (stacktrail_uncompress_zdebug(fuzz_state(), data, size, fuzz_ignore_error,
                                   NULL, &output, &output_size) &&
      output != NULL && output_size > 0) {
    unsigned char *copy = malloc(output_size);
    if (copy != NULL) {
      memcpy(copy, output, output_size);
      free(copy);
    }
  }
  fuzz_release_all();
  return 0;
}
