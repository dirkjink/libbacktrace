// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/testing/failing_mmap.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { RESERVE = 1024 * 1024 };

static struct stacktrail_state *new_state(const char *program, int flags) {
  struct stacktrail_state *const test_state =
      stacktrail_create_state(program, flags, error_callback_create, NULL);

  if (test_state == NULL) {
    exit(EXIT_FAILURE);
  }
  return test_state;
}

// A backtrace in this file.
static __attribute__((noinline)) struct lookup trace(
    struct stacktrail_state *test_state) {
  struct lookup result;

  memset(&result, 0, sizeof result);
  // Something to do after the call: a call at the end would become a jump, and
  // this function would not be on the stack.
  if (stacktrail_full(test_state, 0, lookup_on_frame, lookup_on_error,
                      &result) != 0) {
    check_that("no frame ends the backtrace", 0);
  }
  return result;
}

// Whether the first frame is trace() with its line.
static int is_complete(const struct lookup *result) {
  return result->calls > 1 && result->frames[0].line > 0 &&
         strcmp(result->frames[0].function, "trace") == 0;
}

// Read the program, but no line of this file.
static void initialize(struct stacktrail_state *test_state) {
  struct lookup result;

  memset(&result, 0, sizeof result);
  (void)stacktrail_syminfo(test_state, (uintptr_t)initialize, lookup_on_symbol,
                           lookup_on_error, &result);
  check_that("the program is read", result.calls == 1 && result.errors == 0);
}

// Without a reserve: what was read before is there, and the rest is not.
static void test_no_reserve(const char *program, int flags) {
  struct stacktrail_state *test_state = new_state(program, flags);
  struct lookup result;

  // Use up what is free.
  initialize(test_state);
  set_mmap_fails(1);
  while (stacktrail_alloc(test_state, 64, NULL, NULL) != NULL) {
  }
  result = trace(test_state);
  check_that("without memory there is the name but no line",
             result.calls > 1 && result.errors > 0 &&
                 result.frames[0].line == 0 &&
                 strcmp(result.frames[0].function, "trace") == 0);
  set_mmap_fails(0);

  test_state = new_state(program, flags);
  result = trace(test_state);
  check_that("the first backtrace", is_complete(&result));
  set_mmap_fails(1);
  while (stacktrail_alloc(test_state, 64, NULL, NULL) != NULL) {
  }
  result = trace(test_state);
  check_that("what was read before needs no memory",
             is_complete(&result) && result.errors == 0);
  set_mmap_fails(0);
}

static void test_reserve(const char *program, int flags) {
  struct stacktrail_state *const test_state = new_state(program, flags);
  struct lookup result;
  int count;

  initialize(test_state);
  check_that("reserve", stacktrail_reserve(test_state, RESERVE,
                                           error_callback_create, NULL) == 1);
  count = get_nr_mmaps();
  check_that("reserve what is there already",
             stacktrail_reserve(test_state, RESERVE, error_callback_create,
                                NULL) == 1 &&
                 get_nr_mmaps() == count);

  set_mmap_fails(1);
  result = trace(test_state);
  check_that("a backtrace from the reserve", is_complete(&result) &&
                                                 result.errors == 0 &&
                                                 get_nr_mmaps() == count);

  set_mmap_fails(0);
}

// Large blocks, with a reserve that no backtrace has divided.
static void test_large_blocks(const char *program, int flags) {
  struct stacktrail_state *const test_state = new_state(program, flags);
  void *large;
  void *larger;
  int count;

  (void)stacktrail_reserve(test_state, RESERVE, error_callback_create, NULL);
  count = get_nr_mmaps();

  // More than the reserve has: from the system, and the reserve stays usable.
  larger = stacktrail_alloc(test_state, (size_t)2 * RESERVE, NULL, NULL);
  check_that("more than the reserve", larger != NULL && get_nr_mmaps() > count);
  set_mmap_fails(1);
  check_that(
      "more than the reserve without memory",
      stacktrail_alloc(test_state, (size_t)2 * RESERVE, NULL, NULL) == NULL);

  // A large block returns to the reserve, wherever it starts.
  for (size_t skip = 0; skip < 4096; skip += 1024) {
    large = stacktrail_alloc(test_state, (size_t)RESERVE / 2, NULL, NULL);
    check_that("a large block from the reserve", large != NULL);
    if (large == NULL) {
      break;
    }
    memset(large, 1, (size_t)RESERVE / 2);
    stacktrail_free(test_state, large, (size_t)RESERVE / 2, NULL, NULL);
  }
  set_mmap_fails(0);
}

// The part of a block that is on whole pages does not go to the system.
static void test_whole_pages(const char *program, int flags) {
  enum { PAGES = 64 * 1024 };
  struct stacktrail_state *const test_state = new_state(program, flags);
  unsigned char *block;
  size_t offset;

  (void)stacktrail_reserve(test_state, RESERVE, error_callback_create, NULL);
  set_mmap_fails(1);
  block = stacktrail_alloc(test_state, (size_t)RESERVE / 2, NULL, NULL);
  if (block == NULL) {
    check_that("a block for whole pages", 0);
  } else {
    offset = PAGES - ((uintptr_t)block % PAGES);
    stacktrail_free(test_state, block + offset, PAGES, NULL, NULL);
    // This crashes if the pages are gone.
    memset(block, 1, (size_t)RESERVE / 2);
    check_that("whole pages stay in the reserve", block[offset] == 1);
  }
  set_mmap_fails(0);
}

// The free list has room for 16 blocks. If it is full of large ones, a small
// reserve would not get into it.
static void test_full_list(const char *program, int flags) {
  // A block is larger than the page of a small reserve, and too small to go
  // back to the system.
  enum { BLOCKS = 16, BLOCK = 32 * 1024, SMALL = 1000 };
  static uint64_t blocks[2][BLOCKS][BLOCK / sizeof(uint64_t)];
  struct stacktrail_state *const test_state = new_state(program, flags);
  const int is_threaded = flags != 0;
  int count;
  int passed = 1;

  for (size_t i = 0; i < BLOCKS; ++i) {
    stacktrail_free(test_state, blocks[is_threaded][i], BLOCK, NULL, NULL);
  }
  count = get_nr_mmaps();
  check_that(
      "a small reserve with a full list",
      stacktrail_reserve(test_state, SMALL, error_callback_create, NULL) == 1 &&
          get_nr_mmaps() == count);

  set_mmap_fails(1);
  for (size_t i = 0; i < BLOCKS; ++i) {
    passed &= stacktrail_alloc(test_state, BLOCK, NULL, NULL) != NULL;
    if (i == 0) {
      // Now the list has room, so the reserve must come from the system.
      set_mmap_fails(0);
      check_that("a small reserve with room in the list",
                 stacktrail_reserve(test_state, SMALL, error_callback_create,
                                    NULL) == 1 &&
                     get_nr_mmaps() > count);
      set_mmap_fails(1);
    }
  }
  check_that("the blocks of the list and the reserve are there",
             passed && stacktrail_alloc(test_state, SMALL, NULL, NULL) != NULL);
  set_mmap_fails(0);
}

static void test_errors(const char *program, int flags) {
  struct stacktrail_state *const test_state = new_state(program, flags);
  struct lookup result;

  set_mmap_fails(1);
  memset(&result, 0, sizeof result);
  check_that(
      "no memory to reserve",
      stacktrail_reserve(test_state, RESERVE, lookup_on_error, &result) == 0);
  check_error("the error without memory", &result, failing_mmap_name());
  set_mmap_fails(0);

  memset(&result, 0, sizeof result);
  check_that(
      "too much to reserve",
      stacktrail_reserve(test_state, SIZE_MAX, lookup_on_error, &result) == 0);
  check_error("the error of too much", &result, failing_mmap_name());
  check_that("no error callback",
             stacktrail_reserve(test_state, SIZE_MAX, NULL, NULL) == 0);

#if STACKTRAIL_SUPPORTS_FILE_ONLY
  {
    struct stacktrail_state *const file =
        new_state(program, STACKTRAIL_FLAG_FILE_ONLY);

    memset(&result, 0, sizeof result);
    check_that(
        "a state for a single file",
        stacktrail_reserve(file, RESERVE, lookup_on_error, &result) == 0);
    check_error("the error of a single file", &result, "single file");
    stacktrail_free_state(file, error_callback_create, NULL);
  }
#endif
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: stacktrail_reserve(), and backtraces while the system gives
  //   no more memory, with a reserve and without one, for a state with threads
  //   and one without.
  // Success criteria: with a reserve, the backtrace has lines and asks the
  //   system for nothing; a request that does not fit goes to the system, and
  //   the rest of the reserve stays usable; blocks that are freed stay in it.
  //   If there is no room for a reserve because 16 larger blocks are free, no
  //   memory is requested that would be lost.
  //   Without a reserve, what was read before still has lines, and the rest has
  //   names from the symbol table.
  // Why it matters: a program that runs out of memory is one that needs its
  //   backtrace.
  static const int flags[] = {0, STACKTRAIL_FLAG_THREADED};

  for (size_t i = 0; i < sizeof flags / sizeof flags[0]; ++i) {
    if (flags[i] != 0 && !STACKTRAIL_SUPPORTS_THREADS) {
      continue;
    }
    test_no_reserve(argv[0], flags[i]);
    test_reserve(argv[0], flags[i]);
    test_large_blocks(argv[0], flags[i]);
    test_whole_pages(argv[0], flags[i]);
    test_full_list(argv[0], flags[i]);
    test_errors(argv[0], flags[i]);
  }
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
