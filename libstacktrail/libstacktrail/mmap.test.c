// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { BLOCKS = 200, BLOCK_SIZE_MAX = 40000, LARGE_SIZE = 1 << 20 };

static size_t block_size(size_t i) { return ((i * 7919) % BLOCK_SIZE_MAX) + 1; }

// Blocks of many sizes, small ones and ones of several pages, each filled
// with its own number, allocated and released in two rounds.
static void test_blocks(struct stacktrail_state *test_state) {
  static unsigned char *blocks[BLOCKS];
  int passed = 1;

  for (int round = 0; round < 2; ++round) {
    for (size_t i = 0; i < BLOCKS; ++i) {
      blocks[i] = stacktrail_alloc(test_state, block_size(i),
                                   error_callback_create, NULL);
      if (blocks[i] == NULL) {
        check_that("allocate a block", 0);
        return;
      }
      passed &= (uintptr_t)blocks[i] % sizeof(void *) == 0;
      memset(blocks[i], (int)i, block_size(i));
    }
    for (size_t i = 0; i < BLOCKS; ++i) {
      for (size_t j = 0; j < block_size(i); ++j) {
        passed &= blocks[i][j] == (unsigned char)i;
      }
      stacktrail_free(test_state, blocks[i], block_size(i),
                      error_callback_create, NULL);
    }
  }
  check_that("blocks are aligned and do not overlap", passed);
}

// A block of whole pages that is large enough to go back to the system.
static void test_large_block(struct stacktrail_state *test_state) {
  for (int round = 0; round < 2; ++round) {
    unsigned char *block =
        stacktrail_alloc(test_state, LARGE_SIZE, error_callback_create, NULL);

    if (block == NULL) {
      check_that("allocate a large block", 0);
      return;
    }
    memset(block, 1, LARGE_SIZE);
    check_that("a large block can be written", block[LARGE_SIZE - 1] == 1);
    stacktrail_free(test_state, block, LARGE_SIZE, error_callback_create, NULL);
  }
}

static void test_vector(struct stacktrail_state *test_state) {
  struct stacktrail_vector vector;
  int passed = 1;
  unsigned char *base;

  memset(&vector, 0, sizeof vector);
  for (int round = 0; round < 2; ++round) {
    // After finishing, the vector goes on behind the old content.
    for (size_t i = 0; i < 10000; ++i) {
      uint32_t *p = stacktrail_vector_grow(test_state, &vector, sizeof *p,
                                           error_callback_create, NULL);
      if (p == NULL) {
        check_that("grow a vector", 0);
        return;
      }
      *p = (uint32_t)i;
    }
    base = stacktrail_vector_finish(test_state, &vector, error_callback_create,
                                    NULL);
    if (base == NULL) {
      check_that("finish a vector", 0);
      return;
    }
    for (size_t i = 0; i < 10000; ++i) {
      uint32_t value;
      memcpy(&value, base + (i * sizeof value), sizeof value);
      passed &= value == i;
    }
  }
  check_that("a vector keeps its content", passed);
  check_that("release a vector",
             stacktrail_vector_release(test_state, &vector,
                                       error_callback_create, NULL) == 1);
}

// One that never grew has no memory.
static void test_empty_vector(struct stacktrail_state *test_state) {
  struct stacktrail_vector vector;

  memset(&vector, 0, sizeof vector);
  check_that("release an empty vector",
             stacktrail_vector_release(test_state, &vector,
                                       error_callback_create, NULL) == 1 &&
                 vector.base == NULL && vector.size == 0 && vector.alc == 0);
}

static void on_error(void *data, const char *msg ATTRIBUTE_UNUSED, int errnum) {
  int *errors = data;
  *errors += errnum > 0 ? 1 : 100;
}

// More memory than an address space has left. Half of it can be available to a
// 32-bit program on a 64-bit system.
static void test_no_memory(struct stacktrail_state *test_state) {
  const size_t size = SIZE_MAX - ((size_t)1 << 20);
  int errors = 0;

  check_that("no block of that size",
             stacktrail_alloc(test_state, size, on_error, &errors) == NULL);
  check_that("one error with the reason", errors == 1);
  check_that(
      "no error without a callback",
      stacktrail_alloc(test_state, size, NULL, &errors) == NULL && errors == 1);
}

int main(int argc ATTRIBUTE_UNUSED, char **argv ATTRIBUTE_UNUSED) {
  // What is tested: the allocator of the library, with and without support
  //   for threads: blocks from one byte to 1 MiB, one that the system
  //   cannot give, and vectors that grow, are finished and are released, also
  //   an empty one.
  // Success criteria: the blocks are aligned and keep what is written to
  //   them, also when memory is used a second time; a failure is reported once
  //   and does not disturb later calls; a vector keeps its content while it
  //   moves.
  // Why it matters: the library has its own allocator, so that a signal
  //   handler can use it; a mistake there damages every backtrace.
  for (int flags = 0; flags <= (STACKTRAIL_SUPPORTS_THREADS ? 1 : 0); ++flags) {
    struct stacktrail_state *test_state =
        stacktrail_create_state(NULL, flags, error_callback_create, NULL);
    if (test_state == NULL) {
      return EXIT_FAILURE;
    }
    test_empty_vector(test_state);
    test_no_memory(test_state);
    test_blocks(test_state);
    test_large_block(test_state);
    test_vector(test_state);
  }
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
