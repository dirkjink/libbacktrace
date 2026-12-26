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

// libFuzzer's entry point; the name is fixed by libFuzzer.
// NOLINTNEXTLINE(readability-identifier-naming)
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

// The name is fixed by libFuzzer.
// NOLINTNEXTLINE(readability-identifier-naming)
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  // What is tested: the zstd decompressor of elf_decompress.c with arbitrary
  // bytes. The
  //   first two bytes are the size of the output, which the section header
  //   gives in an ELF file.
  // Success criteria: it ends, and reads and writes inside its buffers.
  // Why it matters: it runs inside a program that may be crashing already, on
  //   a file from outside; damaged debug information must not make it worse.
  if (size < 2) {
    return 0;
  }
  const size_t output_size = (size_t)data[0] | ((size_t)data[1] << 8);
  // The exact size, so that the sanitizer notices a write behind it; malloc(0)
  // may return NULL.
  unsigned char *output = malloc(output_size == 0 ? 1 : output_size);
  if (output == NULL) {
    return 0;
  }
  (void)stacktrail_uncompress_zstd(fuzz_state(), data + 2, size - 2,
                                   fuzz_ignore_error, NULL, output,
                                   output_size);
  free(output);
  fuzz_release_all();
  return 0;
}
