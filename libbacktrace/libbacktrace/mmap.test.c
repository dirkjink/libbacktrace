// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libbacktrace/backtrace.h>
#include <libbacktrace/backtrace_supported.h>
#include <libbacktrace/private/config.h>
#include <libbacktrace/private/internal.h>
#include <libbacktrace/testing/object_file.h>
#include <libbacktrace/testing/testlib.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { BLOCKS = 200, BLOCK_SIZE_MAX = 40000, LARGE_SIZE = 1 << 20 };

static size_t block_size(size_t i) { return ((i * 7919) % BLOCK_SIZE_MAX) + 1; }

// Blocks of many sizes, small ones and ones of several pages, each filled
// with its own number, allocated and released in two rounds.
static void test_blocks(struct backtrace_state *test_state) {
  static unsigned char *blocks[BLOCKS];
  int passed = 1;

  for (int round = 0; round < 2; ++round) {
    for (size_t i = 0; i < BLOCKS; ++i) {
      blocks[i] = backtrace_alloc(test_state, block_size(i),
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
      backtrace_free(test_state, blocks[i], block_size(i),
                     error_callback_create, NULL);
    }
  }
  check_that("blocks are aligned and do not overlap", passed);
}

// A block of whole pages that is large enough to go back to the system.
static void test_large_block(struct backtrace_state *test_state) {
  for (int round = 0; round < 2; ++round) {
    unsigned char *block =
        backtrace_alloc(test_state, LARGE_SIZE, error_callback_create, NULL);

    if (block == NULL) {
      check_that("allocate a large block", 0);
      return;
    }
    memset(block, 1, LARGE_SIZE);
    check_that("a large block can be written", block[LARGE_SIZE - 1] == 1);
    backtrace_free(test_state, block, LARGE_SIZE, error_callback_create, NULL);
  }
}

static void test_vector(struct backtrace_state *test_state) {
  struct backtrace_vector vector;
  int passed = 1;
  unsigned char *base;

  memset(&vector, 0, sizeof vector);
  for (int round = 0; round < 2; ++round) {
    // After finishing, the vector goes on behind the old content.
    for (size_t i = 0; i < 10000; ++i) {
      uint32_t *p = backtrace_vector_grow(test_state, &vector, sizeof *p,
                                          error_callback_create, NULL);
      if (p == NULL) {
        check_that("grow a vector", 0);
        return;
      }
      *p = (uint32_t)i;
    }
    base = backtrace_vector_finish(test_state, &vector, error_callback_create,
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
             backtrace_vector_release(test_state, &vector,
                                      error_callback_create, NULL) == 1);
}

static void on_error(void *data, const char *msg ATTRIBUTE_UNUSED, int errnum) {
  int *errors = data;
  *errors += errnum > 0 ? 1 : 100;
}

// More memory than an address space has left. Half of it can be available to a
// 32-bit program on a 64-bit system.
static void test_no_memory(struct backtrace_state *test_state) {
  const size_t size = SIZE_MAX - ((size_t)1 << 20);
  int errors = 0;

  check_that("no block of that size",
             backtrace_alloc(test_state, size, on_error, &errors) == NULL);
  check_that("one error with the reason", errors == 1);
  check_that(
      "no error without a callback",
      backtrace_alloc(test_state, size, NULL, &errors) == NULL && errors == 1);
}

int main(int argc ATTRIBUTE_UNUSED, char **argv ATTRIBUTE_UNUSED) {
  // What is tested: the allocator of the library, with and without support
  //   for threads: blocks from one byte to 1 MiB, one that the system
  //   cannot give, and vectors that grow, are finished and are released.
  // Success criteria: the blocks are aligned and keep what is written to
  //   them, also when memory is used a second time; a failure is reported once
  //   and does not disturb later calls; a vector keeps its content while it
  //   moves.
  // Why it matters: the library has its own allocator, so that a signal
  //   handler can use it; a mistake there damages every backtrace.
  for (int flags = 0; flags <= (BACKTRACE_SUPPORTS_THREADS ? 1 : 0); ++flags) {
    struct backtrace_state *test_state =
        backtrace_create_state(NULL, flags, error_callback_create, NULL);
    if (test_state == NULL) {
      return EXIT_FAILURE;
    }
    test_no_memory(test_state);
    test_blocks(test_state);
    test_large_block(test_state);
    test_vector(test_state);
  }
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
