// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// Samples for the tests of the decompressors.

#pragma once

#include <libstacktrail/stacktrail.h>

#include <stddef.h>

struct compressed_sample {
  const char *name;
  const char *uncompressed;
  // 0 if UNCOMPRESSED is a string.
  size_t uncompressed_len;
  const char *compressed;
  size_t compressed_len;
};

// The length of the uncompressed data of SAMPLE.
extern size_t sample_length(const struct compressed_sample *sample);

// Checks that GOT with GOT_LENGTH bytes is the uncompressed data of SAMPLE.
// Returns 1 if so, and else prints the difference and returns 0.
extern int sample_matches(const struct compressed_sample *sample,
                          const unsigned char *got, size_t got_length);

// Uncompresses the first SIZE bytes of SAMPLE with the bits MASK of byte INDEX
// changed.  Returns 0 for a wrong result, 1 for the right one or an error.
typedef int (*damaged_sample_function)(struct stacktrail_state *state,
                                       const struct compressed_sample *sample,
                                       size_t size, size_t index,
                                       unsigned char mask);

// Returns a larger text and sets *SIZE to its length, or returns NULL if none
// is there.  The caller frees it.  LIBSTACKTRAIL_TEST_DATA_DIR is where it is
// looked for.
extern unsigned char *read_large_sample(size_t *size);

// Tests each of the COUNT samples cut off at every length, and with each byte
// changed.
extern void test_damaged_samples(struct stacktrail_state *state,
                                 const struct compressed_sample *samples,
                                 size_t count,
                                 damaged_sample_function test_damaged);
