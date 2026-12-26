// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/testing/fuzz_file.h>

#include <stddef.h>
#include <stdint.h>

// libFuzzer's entry point; the name is fixed by libFuzzer.
// NOLINTNEXTLINE(readability-identifier-naming)
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

// The name is fixed by libFuzzer.
// NOLINTNEXTLINE(readability-identifier-naming)
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  // What is tested: the reader of PE/COFF files with arbitrary bytes, behind an
  //   address of 8 bytes to look up.
  // Success criteria: the lookups of a line and of a symbol end, and stay
  // inside
  //   the file; the freed state leaves no memory behind.
  // Why it matters: it runs inside a program that may be crashing already, on
  //   a file from outside; a damaged file must not make it worse.
  fuzz_file(data, size);
  return 0;
}
