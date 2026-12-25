// SPDX-FileCopyrightText: 2020-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Test for libbacktrace LZMA decoder.

#include <libbacktrace/private/config.h>

#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>

#ifdef HAVE_LIBLZMA
#  include <lzma.h>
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
#  define LIBLZMA_CLOCK_GETTIME_ARG CLOCK_PROCESS_CPUTIME_ID
#else
#  define LIBLZMA_CLOCK_GETTIME_ARG CLOCK_REALTIME
#endif

// Some tests for the local lzma inflation code.

struct lzma_test {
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

static const struct lzma_test tests[] = {
    {
        "empty",
        "",
        0,
        ("\xfd\x37\x7a\x58\x5a\x00\x00\x04\xe6\xd6\xb4\x46\x00\x00\x00\x00"
         "\x1c\xdf\x44\x21\x1f\xb6\xf3\x7d\x01\x00\x00\x00\x00\x04\x59\x5a"),
        32,
    },
    {
        "hello",
        "hello, world\n",
        0,
        ("\xfd\x37\x7a\x58\x5a\x00\x00\x04\xe6\xd6\xb4\x46\x02\x00\x21\x01"
         "\x16\x00\x00\x00\x74\x2f\xe5\xa3\x01\x00\x0c\x68\x65\x6c\x6c\x6f"
         "\x2c\x20\x77\x6f\x72\x6c\x64\x0a\x00\x00\x00\x00\x7b\x46\x5a\x81"
         "\xc9\x12\xb8\xea\x00\x01\x25\x0d\x71\x19\xc4\xb6\x1f\xb6\xf3\x7d"
         "\x01\x00\x00\x00\x00\x04\x59\x5a"),
        72,
    },
    {
        "goodbye",
        "goodbye, world",
        0,
        ("\xfd\x37\x7a\x58\x5a\x00\x00\x04\xe6\xd6\xb4\x46\x02\x00\x21\x01"
         "\x16\x00\x00\x00\x74\x2f\xe5\xa3\x01\x00\x0d\x67\x6f\x6f\x64\x62"
         "\x79\x65\x2c\x20\x77\x6f\x72\x6c\x64\x00\x00\x00\xf6\xf8\xa3\x33"
         "\x8c\x4e\xc9\x68\x00\x01\x26\x0e\x08\x1b\xe0\x04\x1f\xb6\xf3\x7d"
         "\x01\x00\x00\x00\x00\x04\x59\x5a"),
        72,
    },
    {
        "CRC32",
        ("hello, checksum\n"
         "hello, checksum\n"
         "hello, checksum\n"
         "hello, checksum\n"
         "hello, checksum\n"),
        0,
        ("\xfd\x37\x7a\x58\x5a\x00\x00\x01\x69\x22\xde\x36\x02\x00\x21\x01"
         "\x16\x00\x00\x00\x74\x2f\xe5\xa3\xe0\x00\x4f\x00\x17\x5d\x00\x34"
         "\x19\x49\xee\x8d\xef\x8c\x69\x2f\xbd\xd1\x7f\x92\x37\x12\xc5\xc1"
         "\x30\x6f\xee\x8c\x00\x00\x00\x00\x2e\x81\xa8\xa0\x00\x01\x2f\x50"
         "\xb2\xdc\xf1\x59\x90\x42\x99\x0d\x01\x00\x00\x00\x00\x01\x59\x5a"),
        80,
    },
    {
        "SHA-256",
        ("hello, checksum\n"
         "hello, checksum\n"
         "hello, checksum\n"
         "hello, checksum\n"
         "hello, checksum\n"),
        0,
        ("\xfd\x37\x7a\x58\x5a\x00\x00\x0a\xe1\xfb\x0c\xa1\x02\x00\x21\x01"
         "\x16\x00\x00\x00\x74\x2f\xe5\xa3\xe0\x00\x4f\x00\x17\x5d\x00\x34"
         "\x19\x49\xee\x8d\xef\x8c\x69\x2f\xbd\xd1\x7f\x92\x37\x12\xc5\xc1"
         "\x30\x6f\xee\x8c\x00\x00\x00\x00\x6c\x80\x1e\x12\x4c\x4c\xe9\x75"
         "\x4d\x50\x73\x7b\x9b\xc2\xaf\x59\xc6\xbd\x2a\x36\x24\x35\x34\x8e"
         "\xc9\xec\x51\x66\x32\xaf\xf8\x30\x00\x01\x4b\x50\x11\x72\x60\x58"
         "\x18\x9b\x4b\x9a\x01\x00\x00\x00\x00\x0a\x59\x5a"),
        108,
    },
    {
        "lc=0, lp=2",
        "hello, checksum\nhello, checksum\nzebra, zebra, zebra, zebra\n",
        0,
        ("\xfd\x37\x7a\x58\x5a\x00\x00\x01\x69\x22\xde\x36\x02\x00\x21\x01"
         "\x16\x00\x00\x00\x74\x2f\xe5\xa3\xe0\x00\x3a\x00\x1f\x6c\x00\x34"
         "\x19\x49\x98\x6f\x16\x02\x88\x06\xff\xaa\x1a\xd2\xb8\xb0\xe3\xb1"
         "\x08\x17\x44\xa1\xa6\x6c\xda\x48\x90\x9d\x95\xb2\x08\x00\x00\x00"
         "\x79\x4f\x30\x85\x00\x01\x37\x3b\x3b\xfc\x8a\x01\x90\x42\x99\x0d"
         "\x01\x00\x00\x00\x00\x01\x59\x5a"),
        88,
    },
    {
        "dictionary reset",
        "hello, checksum\nhello, checksum\n~~~~zebra, zebra, zebra, zebra\n",
        0,
        ("\xfd\x37\x7a\x58\x5a\x00\x00\x01\x69\x22\xde\x36\x02\x00\x21\x01"
         "\x16\x00\x00\x00\x74\x2f\xe5\xa3\xe0\x00\x23\x00\x18\x5d\x00\x34"
         "\x19\x49\xee\x8d\xef\x8c\x69\x2f\xbd\xd1\x7f\x92\x37\x12\xc5\xc0"
         "\xda\x29\x1b\xb7\x8f\x80\x00\xe0\x00\x1a\x00\x0f\x5d\x00\x3d\x19"
         "\x48\x6d\xc7\x0c\x3c\x97\xd7\x68\xc7\x58\x88\x00\x00\x00\x00\x00"
         "\xcb\xae\x1a\x04\x00\x01\x46\x3f\x95\x70\xc3\x30\x90\x42\x99\x0d"
         "\x01\x00\x00\x00\x00\x01\x59\x5a"),
        104,
    },
    {
        // The program xz splits large files; this has --block-size=16.
        "three blocks",
        "hello, blocks\nhello, blocks\nhello, blocks\n",
        0,
        ("\xfd\x37\x7a\x58\x5a\x00\x00\x01\x69\x22\xde\x36\x02\x00\x21\x01"
         "\x16\x00\x00\x00\x74\x2f\xe5\xa3\x01\x00\x0f\x68\x65\x6c\x6c\x6f"
         "\x2c\x20\x62\x6c\x6f\x63\x6b\x73\x0a\x68\x65\x00\x43\xd7\x60\x70"
         "\x02\x00\x21\x01\x16\x00\x00\x00\x74\x2f\xe5\xa3\x01\x00\x0f\x6c"
         "\x6c\x6f\x2c\x20\x62\x6c\x6f\x63\x6b\x73\x0a\x68\x65\x6c\x6c\x00"
         "\x30\x69\x07\xf3\x02\x00\x21\x01\x16\x00\x00\x00\x74\x2f\xe5\xa3"
         "\x01\x00\x09\x6f\x2c\x20\x62\x6c\x6f\x63\x6b\x73\x0a\x00\x00\x00"
         "\x1c\xe9\x7e\xaf\x00\x03\x24\x10\x24\x10\x1e\x0a\x8e\x58\xf5\xaf"
         "\x3e\x30\x0d\x8b\x02\x00\x00\x00\x00\x01\x59\x5a"),
        140,
    },
};

// Files with valid checksums that the decoder has to reject.

static const struct lzma_test invalid_tests[] = {
    {
        "end marker in a chunk",
        NULL,
        0,
        ("\xfd\x37\x7a\x58\x5a\x00\x00\x01\x69\x22\xde\x36\x02\x00\x21\x01"
         "\x16\x00\x00\x00\x74\x2f\xe5\xa3\xe0\x00\x07\x00\x0a\x5d\x00\x30"
         "\xc1\xfb\xff\xff\xff\xe0\x00\x00\x00\x00\x00\x00\x46\x80\x84\xbf"
         "\x00\x01\x22\x08\x39\x7b\xef\x89\x90\x42\x99\x0d\x01\x00\x00\x00"
         "\x00\x01\x59\x5a"),
        68,
    },
    {
        "less data than announced",
        NULL,
        0,
        ("\xfd\x37\x7a\x58\x5a\x00\x00\x01\x69\x22\xde\x36\x02\x00\x21\x01"
         "\x16\x00\x00\x00\x74\x2f\xe5\xa3\xe0\x00\x1f\x00\x16\x5d\x00\x34"
         "\x19\x49\xee\x8d\xef\x8c\x69\x2f\xbd\xd1\x7f\x92\x37\x12\xc5\xc0"
         "\xda\x22\xaa\x00\x00\x00\x00\x00\x39\x33\x18\x99\x00\x01\x2e\x24"
         "\xd6\x58\x82\x17\x90\x42\x99\x0d\x01\x00\x00\x00\x00\x01\x59\x5a"),
        80,
    },
    {
        "first chunk without a reset",
        NULL,
        0,
        ("\xfd\x37\x7a\x58\x5a\x00\x00\x00\xff\x12\xd9\x41\x02\x00\x21\x01"
         "\x16\x00\x00\x00\x74\x2f\xe5\xa3\x80\x00\x1f\x00\x16\x00\x34\x19"
         "\x49\xee\x8d\xef\x8c\x69\x2f\xbd\xd1\x7f\x92\x37\x12\xc5\xc0\xda"
         "\x22\xaa\x00\x00\x00\x00\x00\x00\x00\x01\x29\x20\x08\x0a\xae\x5f"
         "\x06\x72\x9e\x7a\x01\x00\x00\x00\x00\x00\x59\x5a"),
        76,
    },
    {
        "index runs into the footer",
        NULL,
        0,
        ("\xfd\x37\x7a\x58\x5a\x00\x00\x00\xff\x12\xd9\x41\x00\x00\x00\x00"
         "\x01\x80\x80\xa3\xa1\xc2\xb1\x00\x00\x00\x00\x00\x00\x59\x5a"),
        31,
    },
    {
        // 32 bits are not enough for its size.
        "index larger than the data",
        NULL,
        0,
        ("\xfd\x37\x7a\x58\x5a\x00\x00\x01\x69\x22\xde\x36\x87\x2b\xc3\x9f"
         "\xfc\xff\xff\x3f\x00\x01\x59\x5a"),
        24,
    },
    {
        "number in the index with too many bytes",
        NULL,
        0,
        ("\xfd\x37\x7a\x58\x5a\x00\x00\x01\x69\x22\xde\x36\x02\x00\x21\x01"
         "\x16\x00\x00\x00\x74\x2f\xe5\xa3\xe0\x00\x23\x00\x18\x5d\x00\x34"
         "\x19\x49\xee\x8d\xef\x8c\x69\x2f\xbd\xd1\x7f\x92\x37\x12\xc5\xc0"
         "\xda\x29\x1b\xb7\x8f\x80\x00\xe0\x00\x1a\x00\x0f\x5d\x00\x3d\x19"
         "\x48\x6d\xc7\x0c\x3c\x97\xd7\x68\xc7\x58\x88\x00\x00\x00\x00\x00"
         "\xcb\xae\x1a\x04\x00\x01\xc6\x80\x80\x80\x80\x80\x80\x80\x80\x00"
         "\x3f\x00\x00\x00\x39\x26\x81\x35\x23\xd3\x54\x5d\x04\x00\x00\x00"
         "\x00\x01\x59\x5a"),
        116,
    },
};

static void ignore_error(void *data ATTRIBUTE_UNUSED,
                         const char *message ATTRIBUTE_UNUSED,
                         int errnum ATTRIBUTE_UNUSED) {}

// Uncompress the first SIZE bytes of TEST with the bits MASK of byte INDEX
// changed. The copy has the exact size, so that the address sanitizer notices
// a read beyond it. Return 0 for a wrong result that is not reported: the
// format has a checksum.

static int test_damaged(struct backtrace_state *state,
                        const struct lzma_test *test, size_t size, size_t index,
                        unsigned char mask) {
  const size_t length = test->uncompressed_len != 0
                            ? test->uncompressed_len
                            : strlen(test->uncompressed);
  unsigned char *copy = malloc(size == 0 ? 1 : size);
  unsigned char *uncompressed = NULL;
  size_t uncompressed_len = 0;
  int right = 1;

  assert(copy != NULL);
  memcpy(copy, test->compressed, size);
  if (index < size) {
    copy[index] ^= mask;
  }
  if (backtrace_uncompress_lzma(state, copy, size, ignore_error, NULL,
                                &uncompressed, &uncompressed_len) &&
      uncompressed != NULL) {
    // The decoder reads only CRC32, check 1 in the header; with another check,
    // changed bytes may give other data.
    right = uncompressed_len == length &&
            (memcmp(uncompressed, test->uncompressed, length) == 0 ||
             (test->compressed[7] != 1 && size == test->compressed_len));
    backtrace_free(state, uncompressed, uncompressed_len, ignore_error, NULL);
  }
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

// Test that the decoder rejects each of INVALID_TESTS.

static void test_invalid_samples(struct backtrace_state *state) {
  for (size_t i = 0; i < sizeof invalid_tests / sizeof invalid_tests[0]; ++i) {
    const struct lzma_test *test = &invalid_tests[i];
    // The exact size, so that the address sanitizer notices a read beyond it.
    unsigned char *copy = malloc(test->compressed_len);
    unsigned char *uncompressed = NULL;
    size_t uncompressed_len = 0;

    assert(copy != NULL);
    memcpy(copy, test->compressed, test->compressed_len);
    if (backtrace_uncompress_lzma(state, copy, test->compressed_len,
                                  ignore_error, NULL, &uncompressed,
                                  &uncompressed_len)) {
      fprintf(stderr, "test %s: not rejected\n", test->name);
      ++failures;
      backtrace_free(state, uncompressed, uncompressed_len, ignore_error, NULL);
    } else {
      printf("PASS: lzma %s\n", test->name);
    }
    free(copy);
  }
}

// Test the hand coded samples.

static void test_samples(struct backtrace_state *state) {
  size_t i;

  for (i = 0; i < sizeof tests / sizeof tests[0]; ++i) {
    unsigned char *uncompressed;
    size_t uncompressed_len;

    uncompressed = NULL;
    uncompressed_len = 0;
    if (!backtrace_uncompress_lzma(
            state, ((const unsigned char *)tests[i].compressed),
            tests[i].compressed_len, error_callback_compress, NULL,
            &uncompressed, &uncompressed_len)) {
      fprintf(stderr, "test %s: uncompress failed\n", tests[i].name);
      ++failures;
    } else {
      size_t v;

      v = tests[i].uncompressed_len;
      if (v == 0) {
        v = strlen(tests[i].uncompressed);
      }
      if (uncompressed_len != v) {
        fprintf(stderr, "test %s: got uncompressed length %zu, want %zu\n",
                tests[i].name, uncompressed_len, v);
        ++failures;
      } else if (v > 0 && memcmp(tests[i].uncompressed, uncompressed, v) != 0) {
        size_t j;

        fprintf(stderr, "test %s: uncompressed data mismatch\n", tests[i].name);
        for (j = 0; j < v; ++j) {
          if ((unsigned char)tests[i].uncompressed[j] != uncompressed[j]) {
            fprintf(stderr, "  %zu: got %#x want %#x\n", j, uncompressed[j],
                    tests[i].uncompressed[j]);
          }
        }
        ++failures;
      } else {
        printf("PASS: lzma %s\n", tests[i].name);
      }

      backtrace_free(state, uncompressed, uncompressed_len,
                     error_callback_compress, NULL);
    }
  }
}

#if HAVE_LIBLZMA

#endif

// Test a larger text, if available.

static void test_large(struct backtrace_state *state ATTRIBUTE_UNUSED) {
#if HAVE_LIBLZMA
  unsigned char *orig_buf;
  size_t orig_bufsize;
  size_t i;
  lzma_stream initial_stream = LZMA_STREAM_INIT;
  lzma_stream stream;
  unsigned char *compressed_buf;
  size_t compressed_bufsize;
  unsigned char *uncompressed_buf;
  size_t uncompressed_bufsize;
  unsigned char *spare_buf;
  int r;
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
  spare_buf = NULL;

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
    printf("UNSUPPORTED: lzma large\n");
    return;
  }

  stream = initial_stream;
  r = (int)lzma_easy_encoder(&stream, 6, LZMA_CHECK_CRC32);
  if (r != LZMA_OK) {
    fprintf(stderr, "lzma_easy_encoder failed: %d\n", r);
    goto fail;
  }

  compressed_bufsize = orig_bufsize + 100;
  // NOLINTNEXTLINE(clang-analyzer-optin.taint.TaintedAlloc): as above.
  compressed_buf = malloc(compressed_bufsize);
  if (compressed_buf == NULL) {
    perror("malloc");
    goto fail;
  }

  stream.next_in = orig_buf;
  stream.avail_in = orig_bufsize;
  stream.next_out = compressed_buf;
  stream.avail_out = compressed_bufsize;

  do {
    r = (int)lzma_code(&stream, LZMA_FINISH);
    if (r != LZMA_OK && r != LZMA_STREAM_END) {
      fprintf(stderr, "lzma_code failed: %d\n", r);
      goto fail;
    }
  } while (r != LZMA_STREAM_END);

  compressed_bufsize = stream.total_out;

  if (!backtrace_uncompress_lzma(state, (unsigned char *)compressed_buf,
                                 compressed_bufsize, error_callback_compress,
                                 NULL, &uncompressed_buf,
                                 &uncompressed_bufsize)) {
    fprintf(stderr, "lzma large: backtrace_uncompress_lzma failed\n");
    goto fail;
  }

  if (uncompressed_bufsize != orig_bufsize) {
    fprintf(stderr, "lzma large: got uncompressed length %zu, want %zu\n",
            uncompressed_bufsize, orig_bufsize);
    goto fail;
  }

  if (memcmp(uncompressed_buf, orig_buf, uncompressed_bufsize) != 0) {
    fprintf(stderr, "lzma large: uncompressed data mismatch\n");
    goto fail;
  }

  printf("PASS: lzma large\n");

  // NOLINTNEXTLINE(clang-analyzer-optin.taint.TaintedAlloc): as above.
  spare_buf = malloc(orig_bufsize);
  if (spare_buf == NULL) {
    perror("malloc");
    goto fail;
  }

  for (i = 0; i < trials; ++i) {
    cid = LIBLZMA_CLOCK_GETTIME_ARG;
    if (clock_gettime(cid, &ts1) < 0) {
      if (errno == EINVAL) {
        goto done;
      }
      perror("clock_gettime");
      goto done;
    }

    if (!backtrace_uncompress_lzma(state, (unsigned char *)compressed_buf,
                                   compressed_bufsize, error_callback_compress,
                                   NULL, &uncompressed_buf,
                                   &uncompressed_bufsize)) {
      fprintf(stderr, ("lzma large: "
                       "benchmark backtrace_uncompress_lzma failed\n"));
      ++failures;
      goto done;
    }

    if (clock_gettime(cid, &ts2) < 0) {
      perror("clock_gettime");
      goto done;
    }

    ctime = (size_t)((ts2.tv_sec - ts1.tv_sec) * 1000000000);
    ctime += (size_t)(ts2.tv_nsec - ts1.tv_nsec);
    ctimes[i] = ctime;

    stream = initial_stream;

    r = (int)lzma_auto_decoder(&stream, UINT64_MAX, 0);
    if (r != LZMA_OK) {
      fprintf(stderr, "lzma_stream_decoder failed: %d\n", r);
      goto fail;
    }

    stream.next_in = compressed_buf;
    stream.avail_in = compressed_bufsize;
    stream.next_out = spare_buf;
    stream.avail_out = orig_bufsize;

    if (clock_gettime(cid, &ts1) < 0) {
      perror("clock_gettime");
      goto done;
    }

    do {
      r = (int)lzma_code(&stream, LZMA_FINISH);
      if (r != LZMA_OK && r != LZMA_STREAM_END) {
        fprintf(stderr, "lzma_code failed: %d\n", r);
        goto fail;
      }
    } while (r != LZMA_STREAM_END);

    if (clock_gettime(cid, &ts2) < 0) {
      perror("clock_gettime");
      goto done;
    }

    ztime = (size_t)((ts2.tv_sec - ts1.tv_sec) * 1000000000);
    ztime += (size_t)(ts2.tv_nsec - ts1.tv_nsec);
    ztimes[i] = ztime;
  }

  // Toss the highest and lowest times and average the rest.
  ctime = average_time(ctimes, trials);
  ztime = average_time(ztimes, trials);

  printf("backtrace: %zu ns\n", ctime);
  printf("liblzma  : %zu ns\n", ztime);
  printf("ratio    : %g\n", (double)ztime / (double)ctime);

  goto done;

fail:
  printf("FAIL: lzma large\n");
  ++failures;

done:
  free(orig_buf);
  free(compressed_buf);
  free(spare_buf);
  // UNCOMPRESSED_BUF belongs to STATE.

#else  // !HAVE_LIBLZMA

  printf("UNSUPPORTED: lzma large\n");

#endif  // !HAVE_LIBLZMA
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: the LZMA decompressor of elf.c on small samples, one of
  //   them with several blocks, and
  //   on a book that liblzma compresses, where liblzma is installed.
  // Success criteria: the decompressed bytes are the original ones; a sample
  //   that is cut off is reported, and so is one that is changed at any byte
  //   if its checksum is CRC32, the only one that the decoder verifies.
  // Why it matters: a distribution such as Fedora ships its symbol
  //   tables compressed with LZMA; the library must not depend on
  //   liblzma to read them.
  struct backtrace_state *state;

  state = backtrace_create_state(argv[0], BACKTRACE_SUPPORTS_THREADS,
                                 error_callback_create, NULL);

  test_samples(state);
  test_damaged_samples(state);
  test_invalid_samples(state);
  test_large(state);

  exit(failures != 0 ? EXIT_FAILURE : EXIT_SUCCESS);
}
