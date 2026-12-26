// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/testing/compressed_sample.h>

#include <libstacktrail/testing/testlib.h>

#include <stdio.h>
#include <string.h>

size_t sample_length(const struct compressed_sample *sample) {
  return sample->uncompressed_len != 0 ? sample->uncompressed_len
                                       : strlen(sample->uncompressed);
}

int sample_matches(const struct compressed_sample *sample,
                   const unsigned char *got, size_t got_length) {
  const size_t length = sample_length(sample);

  if (got_length != length) {
    fprintf(stderr, "test %s: got uncompressed length %zu, want %zu\n",
            sample->name, got_length, length);
    return 0;
  }
  if (length == 0 || memcmp(sample->uncompressed, got, length) == 0) {
    return 1;
  }
  fprintf(stderr, "test %s: uncompressed data mismatch\n", sample->name);
  for (size_t i = 0; i < length; ++i) {
    const unsigned char want = (unsigned char)sample->uncompressed[i];

    if (want != got[i]) {
      fprintf(stderr, "  %zu: got %#x want %#x\n", i, got[i], want);
    }
  }
  return 0;
}

void test_damaged_samples(struct stacktrail_state *state,
                          const struct compressed_sample *samples, size_t count,
                          damaged_sample_function test_damaged) {
  int passed = 1;

  for (size_t i = 0; i < count; ++i) {
    const size_t size = samples[i].compressed_len;

    for (size_t cut = 0; cut < size; ++cut) {
      if (!test_damaged(state, &samples[i], cut, 0, 0)) {
        fprintf(stderr, "test %s: cut off at %zu\n", samples[i].name, cut);
        passed = 0;
      }
    }
    for (size_t j = 0; j < size; ++j) {
      for (unsigned mask = 1; mask <= 0x80; mask <<= 1) {
        if (!test_damaged(state, &samples[i], size, j, (unsigned char)mask)) {
          fprintf(stderr, "test %s: byte %zu changed by %#x\n", samples[i].name,
                  j, mask);
          passed = 0;
        }
      }
    }
  }
  check_that("damaged samples", passed);
}
