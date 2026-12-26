// SPDX-FileCopyrightText: 2022-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Test for libbacktrace zstd code.

#include <libbacktrace/private/config.h>

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>

#ifdef HAVE_ZSTD
#  include <zstd.h>
#endif

#include <libbacktrace/backtrace.h>
#include <libbacktrace/backtrace_supported.h>
#include <libbacktrace/private/internal.h>
#include <libbacktrace/testing/testlib.h>

#ifndef HAVE_CLOCK_GETTIME

typedef int xclockid_t;

static int xclock_gettime(xclockid_t id ATTRIBUTE_UNUSED,
                          struct timespec *ts ATTRIBUTE_UNUSED) {
  errno = EINVAL;
  return -1;
}

#  define clockid_t xclockid_t
#  define clock_gettime xclock_gettime
#  undef CLOCK_REALTIME
#  define CLOCK_REALTIME 0

#endif  // !defined(HAVE_CLOCK_GETTIME)

#ifdef CLOCK_PROCESS_CPUTIME_ID
#  define ZSTD_CLOCK_GETTIME_ARG CLOCK_PROCESS_CPUTIME_ID
#else
#  define ZSTD_CLOCK_GETTIME_ARG CLOCK_REALTIME
#endif

// Some tests for the local zstd inflation code.

struct zstd_test {
  const char *name;
  const char *uncompressed;
  size_t uncompressed_len;
  const char *compressed;
  size_t compressed_len;
};

// Error callback.

static void error_callback_compress(void *vdata ATTRIBUTE_UNUSED,
                                    const char *msg, int errnum) {
  fprintf(stderr, "%s", msg);
  if (errnum > 0) {
    fprintf(stderr, ": %s", strerror(errnum));
  }
  fprintf(stderr, "\n");
  exit(EXIT_FAILURE);
}

static const struct zstd_test tests[] = {
    {
        // Its Huffman weights are a stream of two bytes, shorter than the four
        // bytes that the decoder reads at once.
        "short weights",
        "3203003300031321032033100233203032023000000133000010330303033012"
        "0300002120000030033030303303202300200302320001330202023033333300"
        "0300011202013001103003000312000233330231022310330010333033300103"
        "3030300030202030033003233023332300000002130302220102230302320312"
        "2310330330200020033220232120310030301013323303213120233032332030"
        "0200231000330133010333010303230333032002220223022033100112200233"
        "0020302320203102000220003312330123300133333330012000312303000030"
        "3302201002223303322020000303333133302230303313030002300330032203"
        "0320000031003030313203032330000031033201023003003",
        0,
        "\x28\xb5\x2f\xfd\x60\x31\x01\xa5\x04\x00\x16\x23\x24\x06\xf0\x19"
        "\x03\x52\x7a\x0c\x20\x00\x21\x00\x23\x00\x61\x06\x78\xaf\xaa\x65"
        "\x66\xe1\x29\x3b\x97\x69\x6d\xeb\x7e\x90\x6f\xb0\xb6\x15\x5f\xf8"
        "\xcb\xb4\xa9\x8c\x9a\x22\xa1\xd7\x4d\x01\x48\x99\xd4\x79\xd6\x8a"
        "\x12\x34\x65\x4b\x62\x92\x0d\xf9\x97\x2a\x2b\x5d\x37\xb3\xb7\x15"
        "\x57\xab\xb8\xa2\x24\xca\xaa\x3c\xe8\x5d\xe0\xe1\x0a\x56\x50\x4f"
        "\x9e\x68\xa6\x6c\xae\x9c\x00\xa3\x26\x4b\x26\x39\xad\x96\x16\xab"
        "\x58\x58\x47\x39\x37\x95\x56\x06\x21\xad\x14\x62\x1b\x4d\xdd\x25"
        "\xa6\xa2\x5f\x69\x13\xda\x46\x3f\x6d\xd2\x75\x79\x43\x6d\xc9\x0a"
        "\x55\xfb\x4c\x6a\x25\x19\x93\xb5\x6f\x41\x0f\xae\xaa\x00",
        158,
    },
    {
        "empty",
        "",
        0,
        "\x28\xb5\x2f\xfd\x24\x00\x01\x00\x00\x99\xe9\xd8\x51",
        13,
    },
    {
        "hello",
        "hello, world\n",
        0,
        ("\x28\xb5\x2f\xfd\x24\x0d\x69\x00\x00\x68\x65\x6c\x6c\x6f\x2c\x20"
         "\x77\x6f\x72\x6c\x64\x0a\x4c\x1f\xf9\xf1"),
        26,
    },
    {
        "goodbye",
        "goodbye, world",
        0,
        ("\x28\xb5\x2f\xfd\x24\x0e\x71\x00\x00\x67\x6f\x6f\x64\x62\x79\x65"
         "\x2c\x20\x77\x6f\x72\x6c\x64\x61\x7b\x4b\x83"),
        27,
    },
    {
        "ranges",
        ("\xcc\x11\x00\x00\x00\x00\x00\x00\xd5\x13\x00\x00\x00\x00\x00\x00"
         "\x1c\x14\x00\x00\x00\x00\x00\x00\x72\x14\x00\x00\x00\x00\x00\x00"
         "\x9d\x14\x00\x00\x00\x00\x00\x00\xd5\x14\x00\x00\x00\x00\x00\x00"
         "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
         "\xfb\x12\x00\x00\x00\x00\x00\x00\x09\x13\x00\x00\x00\x00\x00\x00"
         "\x0c\x13\x00\x00\x00\x00\x00\x00\xcb\x13\x00\x00\x00\x00\x00\x00"
         "\x29\x14\x00\x00\x00\x00\x00\x00\x4e\x14\x00\x00\x00\x00\x00\x00"
         "\x9d\x14\x00\x00\x00\x00\x00\x00\xd5\x14\x00\x00\x00\x00\x00\x00"
         "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
         "\xfb\x12\x00\x00\x00\x00\x00\x00\x09\x13\x00\x00\x00\x00\x00\x00"
         "\x67\x13\x00\x00\x00\x00\x00\x00\xcb\x13\x00\x00\x00\x00\x00\x00"
         "\x9d\x14\x00\x00\x00\x00\x00\x00\xd5\x14\x00\x00\x00\x00\x00\x00"
         "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
         "\x5f\x0b\x00\x00\x00\x00\x00\x00\x6c\x0b\x00\x00\x00\x00\x00\x00"
         "\x7d\x0b\x00\x00\x00\x00\x00\x00\x7e\x0c\x00\x00\x00\x00\x00\x00"
         "\x38\x0f\x00\x00\x00\x00\x00\x00\x5c\x0f\x00\x00\x00\x00\x00\x00"
         "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
         "\x83\x0c\x00\x00\x00\x00\x00\x00\xfa\x0c\x00\x00\x00\x00\x00\x00"
         "\xfd\x0d\x00\x00\x00\x00\x00\x00\xef\x0e\x00\x00\x00\x00\x00\x00"
         "\x14\x0f\x00\x00\x00\x00\x00\x00\x38\x0f\x00\x00\x00\x00\x00\x00"
         "\x9f\x0f\x00\x00\x00\x00\x00\x00\xac\x0f\x00\x00\x00\x00\x00\x00"
         "\xdb\x0f\x00\x00\x00\x00\x00\x00\xff\x0f\x00\x00\x00\x00\x00\x00"
         "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
         "\xfd\x0d\x00\x00\x00\x00\x00\x00\xd8\x0e\x00\x00\x00\x00\x00\x00"
         "\x9f\x0f\x00\x00\x00\x00\x00\x00\xac\x0f\x00\x00\x00\x00\x00\x00"
         "\xdb\x0f\x00\x00\x00\x00\x00\x00\xff\x0f\x00\x00\x00\x00\x00\x00"
         "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
         "\xfa\x0c\x00\x00\x00\x00\x00\x00\xea\x0d\x00\x00\x00\x00\x00\x00"
         "\xef\x0e\x00\x00\x00\x00\x00\x00\x14\x0f\x00\x00\x00\x00\x00\x00"
         "\x5c\x0f\x00\x00\x00\x00\x00\x00\x9f\x0f\x00\x00\x00\x00\x00\x00"
         "\xac\x0f\x00\x00\x00\x00\x00\x00\xdb\x0f\x00\x00\x00\x00\x00\x00"
         "\xff\x0f\x00\x00\x00\x00\x00\x00\x2c\x10\x00\x00\x00\x00\x00\x00"
         "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
         "\x60\x11\x00\x00\x00\x00\x00\x00\xd1\x16\x00\x00\x00\x00\x00\x00"
         "\x40\x0b\x00\x00\x00\x00\x00\x00\x2c\x10\x00\x00\x00\x00\x00\x00"
         "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
         "\x7a\x00\x00\x00\x00\x00\x00\x00\xb6\x00\x00\x00\x00\x00\x00\x00"
         "\x9f\x01\x00\x00\x00\x00\x00\x00\xa7\x01\x00\x00\x00\x00\x00\x00"
         "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
         "\x7a\x00\x00\x00\x00\x00\x00\x00\xa9\x00\x00\x00\x00\x00\x00\x00"
         "\x9f\x01\x00\x00\x00\x00\x00\x00\xa7\x01\x00\x00\x00\x00\x00\x00"
         "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"),
        672,
        ("\x28\xb5\x2f\xfd\x64\xa0\x01\x2d\x05\x00\xc4\x04\xcc\x11\x00\xd5"
         "\x13\x00\x1c\x14\x00\x72\x9d\xd5\xfb\x12\x00\x09\x0c\x13\xcb\x13"
         "\x29\x4e\x67\x5f\x0b\x6c\x0b\x7d\x0b\x7e\x0c\x38\x0f\x5c\x0f\x83"
         "\x0c\xfa\x0c\xfd\x0d\xef\x0e\x14\x38\x9f\x0f\xac\x0f\xdb\x0f\xff"
         "\x0f\xd8\x9f\xac\xdb\xff\xea\x5c\x2c\x10\x60\xd1\x16\x40\x0b\x7a"
         "\x00\xb6\x00\x9f\x01\xa7\x01\xa9\x36\x20\xa0\x83\x14\x34\x63\x4a"
         "\x21\x70\x8c\x07\x46\x03\x4e\x10\x62\x3c\x06\x4e\xc8\x8c\xb0\x32"
         "\x2a\x59\xad\xb2\xf1\x02\x82\x7c\x33\xcb\x92\x6f\x32\x4f\x9b\xb0"
         "\xa2\x30\xf0\xc0\x06\x1e\x98\x99\x2c\x06\x1e\xd8\xc0\x03\x56\xd8"
         "\xc0\x03\x0f\x6c\xe0\x01\xf1\xf0\xee\x9a\xc6\xc8\x97\x99\xd1\x6c"
         "\xb4\x21\x45\x3b\x10\xe4\x7b\x99\x4d\x8a\x36\x64\x5c\x77\x08\x02"
         "\xcb\xe0\xce"),
        179,
    },
    {
        "window-descriptor",
        "hello, world\n",
        0,
        ("\x28\xb5\x2f\xfd"
         "\x04"  // no Single_Segment_flag; Frame_Content_Size_flag = 0
         "\x00"  // Window_Descriptor
         "\x69\x00\x00"
         "\x68\x65\x6c\x6c\x6f\x2c\x20\x77\x6f\x72\x6c\x64\x0a"
         "\x4c\x1f\xf9\xf1"),
        26,
    },
    {
        "window-descriptor-and-content-size",
        "hello, world\n",
        0,
        ("\x28\xb5\x2f\xfd"
         "\x84"  // no Single_Segment_flag; Frame_Content_Size_flag = 2
         "\x00"  // Window_Descriptor
         "\x0d\x00\x00\x00"  // Frame_Content_Size
         "\x69\x00\x00"
         "\x68\x65\x6c\x6c\x6f\x2c\x20\x77\x6f\x72\x6c\x64\x0a"
         "\x4c\x1f\xf9\xf1"),
        30,
    },
    {
        // The last table and the bits behind it take three bytes, fewer than
        // the reader takes at once.
        "short table at end",
        "abcabcd",
        0,
        ("\x28\xb5\x2f\xfd\x20\x07\x65\x00\x00\x20\x61\x62\x63\x64\x01\x58"
         "\x03\x02\x10\x3f\x82"),
        21,
    },
    {
        "rle-sequence-tables",
        "AAAA",
        0,
        ("\x28\xb5\x2f\xfd"
         "\x20"          // Single_Segment_flag; Frame_Content_Size_flag = 0
         "\x04"          // Frame_Content_Size
         "\x45\x00\x00"  // Last_Block, Compressed_Block, size 8
         "\x08"          // Raw_Literals_Block, Regenerated_Size 1
         "A"
         "\x01"    // Number_of_Sequences
         "\x54"    // RLE literals length, offset, and match length tables
         "\x01"    // literal length code: 1
         "\x00"    // offset code: repeat offset 1
         "\x00"    // match length code: 3
         "\x80"),  // bitstream end marker
        17,
    },
    {
        // Offsets 8, 7, 6 and again 8: without literals, the value 2 means the
        // third last offset, and 3 the last one minus 1.
        "repeated offset minus one",
        "abcdefghabcefgabcbce",
        0,
        ("\x28\xb5\x2f\xfd"
         "\x20"          // Single_Segment_flag; Frame_Content_Size_flag = 0
         "\x14"          // Frame_Content_Size
         "\x40\x00\x00"  // Raw_Block, size 8
         "abcdefgh"
         "\x3d\x00\x00"  // Last_Block, Compressed_Block, size 7
         "\x00"          // Raw_Literals_Block, Regenerated_Size 0
         "\x04"          // Number_of_Sequences
         "\x54"          // RLE literals length, offset, and match length tables
         "\x00"          // literal length code: 0
         "\x01"          // offset code: 2 or 3, with one bit for each
         "\x00"          // match length code: 3
         "\x16"),        // end marker, then the bits 0, 1, 1, 0
        27,
    },
};

// Uncompress TEST from a buffer that is OFFSET bytes away from an aligned one:
// the decoder reads aligned words.

static void test_sample(struct backtrace_state *state,
                        const struct zstd_test *test, size_t offset) {
  unsigned char *compressed;
  unsigned char *uncompressed;
  size_t uncompressed_len;
  size_t j;

  uncompressed_len = test->uncompressed_len;
  if (uncompressed_len == 0) {
    uncompressed_len = strlen(test->uncompressed);
  }

  compressed = (unsigned char *)malloc(offset + test->compressed_len);
  uncompressed = (unsigned char *)malloc(uncompressed_len + 1);
  if (compressed == NULL || uncompressed == NULL) {
    perror("malloc");
    fprintf(stderr, "test %s: uncompress failed\n", test->name);
    ++failures;
    free(compressed);
    free(uncompressed);
    return;
  }
  memcpy(compressed + offset, test->compressed, test->compressed_len);

  if (!backtrace_uncompress_zstd(state, compressed + offset,
                                 test->compressed_len, error_callback_compress,
                                 NULL, uncompressed, uncompressed_len)) {
    fprintf(stderr, "FAIL: test %s at offset %zu: uncompress failed\n",
            test->name, offset);
    ++failures;
  } else if (memcmp(test->uncompressed, uncompressed, uncompressed_len) != 0) {
    fprintf(stderr, "FAIL: test %s at offset %zu: uncompressed data mismatch\n",
            test->name, offset);
    for (j = 0; j < uncompressed_len; ++j) {
      if ((unsigned char)test->uncompressed[j] != uncompressed[j]) {
        fprintf(stderr, "  %zu: got %#x want %#x\n", j, uncompressed[j],
                test->uncompressed[j]);
      }
    }
    ++failures;
  } else {
    printf("PASS: uncompress %s at offset %zu\n", test->name, offset);
  }

  free(compressed);
  free(uncompressed);
}

static void ignore_error(void *data ATTRIBUTE_UNUSED,
                         const char *message ATTRIBUTE_UNUSED,
                         int errnum ATTRIBUTE_UNUSED) {}

// Uncompress the first SIZE bytes of TEST with the bits MASK of byte INDEX
// changed. The copy has the exact size, so that the address sanitizer notices
// a read beyond it. Return 0 for a wrong result: the frame says how long
// it is, but has no checksum that the decoder reads, so other data is not
// wrong.

static int test_damaged(struct backtrace_state *state,
                        const struct zstd_test *test, size_t size, size_t index,
                        unsigned char mask) {
  const size_t length = test->uncompressed_len != 0
                            ? test->uncompressed_len
                            : strlen(test->uncompressed);
  unsigned char *copy = malloc(size == 0 ? 1 : size);
  unsigned char *uncompressed = malloc(length == 0 ? 1 : length);
  int right;

  assert(copy != NULL && uncompressed != NULL);
  memcpy(copy, test->compressed, size);
  if (index < size) {
    copy[index] ^= mask;
  }
  right = !backtrace_uncompress_zstd(state, copy, size, ignore_error, NULL,
                                     uncompressed, length) ||
          size == test->compressed_len || length == 0;
  free(uncompressed);
  free(copy);
  return right;
}

// Test each sample cut off at every length, and with each byte changed.

static void test_damaged_samples(struct backtrace_state *state) {
  int passed = 1;

  for (size_t i = 0; i < sizeof tests / sizeof tests[0]; ++i) {
    const size_t size = tests[i].compressed_len;

    for (size_t cut = 0; cut < size; ++cut) {
      if (!test_damaged(state, &tests[i], cut, 0, 0)) {
        fprintf(stderr, "test %s: cut off at %zu\n", tests[i].name, cut);
        passed = 0;
      }
    }
    for (size_t j = 0; j < size; ++j) {
      for (unsigned mask = 1; mask <= 0x80; mask <<= 1) {
        if (!test_damaged(state, &tests[i], size, j, (unsigned char)mask)) {
          fprintf(stderr, "test %s: byte %zu changed by %#x\n", tests[i].name,
                  j, mask);
          passed = 0;
        }
      }
    }
  }
  if (!passed) {
    ++failures;
  }
  printf("%s: damaged samples\n", passed ? "PASS" : "FAIL");
}

// Test the hand coded samples.

// A block with so many sequences that their number takes three bytes. Each one
// copies three bytes from the third last offset, so 8, 4 and 1 in turn.
static void test_many_sequences(struct backtrace_state *state) {
  enum {
    SEQUENCES = 0x7f00 + 0x0105,
    START = 8,
    SIZE = START + (3 * SEQUENCES)
  };
  static const size_t offsets[] = {8, 4, 1};
  static const unsigned char header[] = {
      0x28, 0xb5, 0x2f, 0xfd,
      0xa0,  // Single_Segment_flag; Frame_Content_Size_flag = 2
      SIZE & 0xff, (SIZE >> 8) & 0xff, (SIZE >> 16) & 0xff, 0,
      // Raw_Block, size 8
      0x40, 0x00, 0x00, 'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h'};
  static const unsigned char block[] = {
      0x00,              // Raw_Literals_Block, Regenerated_Size 0
      0xff, 0x05, 0x01,  // Number_of_Sequences
      0x54,              // RLE literals length, offset, match length tables
      0x00, 0x01, 0x00};
  static unsigned char
      compressed[sizeof header + 3 + sizeof block + (SEQUENCES / 8) + 1];
  static unsigned char expected[SIZE];
  static unsigned char uncompressed[SIZE];
  // Of the block: Last_Block, Compressed_Block.
  const size_t block_size = sizeof block + (SEQUENCES / 8) + 1;
  const size_t block_header = (block_size << 3) | (2 << 1) | 1;
  size_t size = sizeof header;
  int passed;

  // One bit for each sequence, all 0, and the end marker above them.
  memcpy(compressed, header, sizeof header);
  for (int i = 0; i < 3; ++i) {
    compressed[size] = (unsigned char)(block_header >> (8 * i));
    ++size;
  }
  memcpy(compressed + size, block, sizeof block);
  compressed[sizeof compressed - 1] = 1 << (SEQUENCES % 8);

  memcpy(expected, "abcdefgh", START);
  for (size_t i = START; i < SIZE; ++i) {
    expected[i] = expected[i - offsets[((i - START) / 3) % 3]];
  }
  passed = backtrace_uncompress_zstd(state, compressed, sizeof compressed,
                                     error_callback_compress, NULL,
                                     uncompressed, SIZE) &&
           memcmp(uncompressed, expected, SIZE) == 0;
  printf("%s: many sequences\n", passed ? "PASS" : "FAIL");
  failures += !passed;
}

static void test_samples(struct backtrace_state *state) {
  size_t i;
  size_t offset;

  for (i = 0; i < sizeof tests / sizeof tests[0]; ++i) {
    for (offset = 0; offset < sizeof(uint32_t); ++offset) {
      test_sample(state, &tests[i], offset);
    }
  }
}

#ifdef HAVE_ZSTD

#endif

// Test a larger text, if available.

static void test_large(struct backtrace_state *state ATTRIBUTE_UNUSED) {
#ifdef HAVE_ZSTD
  unsigned char *orig_buf;
  size_t orig_bufsize;
  size_t i;
  char *compressed_buf;
  size_t compressed_size;
  size_t chunk_size;
  unsigned char *uncompressed_buf;
  size_t r;
  clockid_t cid;
  struct timespec ts1;
  struct timespec ts2;
  size_t ctime;
  size_t ztime;
  const size_t trials = 16;
  size_t ctimes[16];
  size_t ztimes[16];
  static const char *const names[] = {
      "isaac_newton_opticks.txt",
      "../libgo/go/testdata/isaac_newton_opticks.txt",
  };

  orig_buf = NULL;
  orig_bufsize = 0;
  uncompressed_buf = NULL;
  compressed_buf = NULL;

  for (i = 0; i < sizeof names / sizeof names[0]; ++i) {
    size_t len;
    char *namebuf;
    FILE *e;
    struct stat st;
    char *rbuf;
    size_t got;

    len = strlen(LIBBACKTRACE_TEST_DATA_DIR) + strlen(names[i]) + 2;
    namebuf = malloc(len);
    if (namebuf == NULL) {
      perror("malloc");
      goto fail;
    }
    snprintf(namebuf, len, "%s/%s", LIBBACKTRACE_TEST_DATA_DIR, names[i]);
    e = fopen(namebuf, "r");
    free(namebuf);
    if (e == NULL) {
      continue;
    }
    if (fstat(fileno(e), &st) < 0) {
      perror("fstat");
      fclose(e);
      continue;
    }
    // The file is one of the test data.
    // NOLINTNEXTLINE(clang-analyzer-optin.taint.TaintedAlloc)
    rbuf = malloc((size_t)st.st_size);
    if (rbuf == NULL) {
      perror("malloc");
      fclose(e);
      goto fail;
    }
    got = fread(rbuf, 1, (size_t)st.st_size, e);
    fclose(e);
    if (got > 0) {
      orig_buf = (unsigned char *)rbuf;
      orig_bufsize = got;
      break;
    }
    free(rbuf);
  }

  if (orig_buf == NULL) {
    // We couldn't find an input file.
    printf("UNSUPPORTED: zstd large\n");
    return;
  }

  // Split the input into 100K chunks. This is to approximate the fact that lld
  // splits the input into 1M shards.

  compressed_size = 0;
  compressed_buf = NULL;
  chunk_size = 100 << 10;
  for (i = 0; i < orig_bufsize; i += chunk_size) {
    size_t chunk_input_size;
    size_t chunk_compressed_size;
    char *grown_buf;

    chunk_input_size = orig_bufsize - i;
    if (chunk_input_size > chunk_size) {
      chunk_input_size = chunk_size;
    }

    chunk_compressed_size = ZSTD_compressBound(chunk_input_size);
    grown_buf =
        realloc(compressed_buf, compressed_size + chunk_compressed_size);
    if (grown_buf == NULL) {
      perror("realloc");
      goto fail;
    }
    compressed_buf = grown_buf;

    r = ZSTD_compress(compressed_buf + compressed_size, chunk_compressed_size,
                      orig_buf + i, chunk_input_size, 3);
    if (ZSTD_isError(r)) {
      fprintf(stderr, "zstd compress failed: %s\n", ZSTD_getErrorName(r));
      goto fail;
    }
    compressed_size += r;
  }

  uncompressed_buf = malloc(orig_bufsize);
  if (uncompressed_buf == NULL) {
    perror("malloc");
    goto fail;
  }

  if (!backtrace_uncompress_zstd(state, (unsigned char *)compressed_buf,
                                 compressed_size, error_callback_compress, NULL,
                                 uncompressed_buf, orig_bufsize)) {
    fprintf(stderr, "zstd large: backtrace_uncompress_zstd failed\n");
    goto fail;
  }

  if (memcmp(uncompressed_buf, orig_buf, orig_bufsize) != 0) {
    size_t j;

    fprintf(stderr, "zstd large: uncompressed data mismatch\n");
    for (j = 0; j < orig_bufsize; ++j) {
      if (orig_buf[j] != uncompressed_buf[j]) {
        fprintf(stderr, "  %zu: got %#x want %#x\n", j, uncompressed_buf[j],
                orig_buf[j]);
      }
    }
    goto fail;
  }

  printf("PASS: zstd large\n");

  for (i = 0; i < trials; ++i) {
    cid = ZSTD_CLOCK_GETTIME_ARG;
    if (clock_gettime(cid, &ts1) < 0) {
      if (errno == EINVAL) {
        goto done;
      }
      perror("clock_gettime");
      goto done;
    }

    if (!backtrace_uncompress_zstd(state, (unsigned char *)compressed_buf,
                                   compressed_size, error_callback_compress,
                                   NULL, uncompressed_buf, orig_bufsize)) {
      fprintf(stderr, ("zstd large: "
                       "benchmark backtrace_uncompress_zstd failed\n"));
      ++failures;
      goto done;
    }

    if (clock_gettime(cid, &ts2) < 0) {
      perror("clock_gettime");
      goto done;
    }

    ctime = (size_t)(ts2.tv_sec - ts1.tv_sec) * 1000000000;
    ctime += (size_t)(ts2.tv_nsec - ts1.tv_nsec);
    ctimes[i] = ctime;

    if (clock_gettime(cid, &ts1) < 0) {
      perror("clock_gettime");
      goto done;
    }

    r = ZSTD_decompress(uncompressed_buf, orig_bufsize, compressed_buf,
                        compressed_size);

    if (clock_gettime(cid, &ts2) < 0) {
      perror("clock_gettime");
      goto done;
    }

    if (ZSTD_isError(r)) {
      fprintf(stderr, "zstd large: benchmark zlib uncompress failed: %s\n",
              ZSTD_getErrorName(r));
      goto done;
    }

    ztime = (size_t)(ts2.tv_sec - ts1.tv_sec) * 1000000000;
    ztime += (size_t)(ts2.tv_nsec - ts1.tv_nsec);
    ztimes[i] = ztime;
  }

  // Toss the highest and lowest times and average the rest.
  ctime = average_time(ctimes, trials);
  ztime = average_time(ztimes, trials);

  printf("backtrace: %zu ns\n", ctime);
  printf("zstd     : %zu ns\n", ztime);
  printf("ratio    : %g\n", (double)ztime / (double)ctime);

  goto done;

fail:
  printf("FAIL: zstd large\n");
  ++failures;

done:
  free(orig_buf);
  free(compressed_buf);
  free(uncompressed_buf);

#else  // !HAVE_ZSTD

  printf("UNSUPPORTED: zstd large\n");

#endif  // !HAVE_ZSTD
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: the zstd decompressor of elf.c on small samples and
  //   on a book that libzstd compresses, where libzstd is installed.
  // Success criteria: the decompressed bytes are the original ones; a sample
  //   that is cut off or changed at any byte ends without a crash, and one
  //   that is cut off is reported.
  // Why it matters: debug sections may be compressed with zstd; the
  //   library must not depend on libzstd to read them.
  struct backtrace_state *state;

  state = backtrace_create_state(argv[0], BACKTRACE_SUPPORTS_THREADS,
                                 error_callback_create, NULL);

  test_samples(state);
  test_many_sequences(state);
  test_damaged_samples(state);
  test_large(state);

  exit(failures != 0 ? EXIT_FAILURE : EXIT_SUCCESS);
}
