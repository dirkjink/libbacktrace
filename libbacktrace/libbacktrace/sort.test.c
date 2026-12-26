// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Test for libbacktrace internal sort function.

#include <libbacktrace/backtrace.h>
#include <libbacktrace/private/config.h>
#include <libbacktrace/private/internal.h>

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

// Test the local qsort implementation.

#define MAX 10

struct test {
  size_t count;
  int input[MAX];
  int output[MAX];
};

static struct test tests[] = {
    {10, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10}, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10}},
    {9, {1, 2, 3, 4, 5, 6, 7, 8, 9}, {1, 2, 3, 4, 5, 6, 7, 8, 9}},
    {
        10,
        {10, 9, 8, 7, 6, 5, 4, 3, 2, 1},
        {1, 2, 3, 4, 5, 6, 7, 8, 9, 10},
    },
    {
        9,
        {9, 8, 7, 6, 5, 4, 3, 2, 1},
        {1, 2, 3, 4, 5, 6, 7, 8, 9},
    },
    {
        10,
        {2, 4, 6, 8, 10, 1, 3, 5, 7, 9},
        {1, 2, 3, 4, 5, 6, 7, 8, 9, 10},
    },
    {
        5,
        {4, 5, 3, 1, 2},
        {1, 2, 3, 4, 5},
    },
    {
        5,
        {1, 1, 1, 1, 1},
        {1, 1, 1, 1, 1},
    },
    {
        5,
        {1, 1, 2, 1, 1},
        {1, 1, 1, 1, 2},
    },
    {
        5,
        {2, 1, 1, 1, 1},
        {1, 1, 1, 1, 2},
    },
};

static size_t comparisons;

static int compare(const void *a, const void *b) {
  const int *ai = (const int *)a;
  const int *bi = (const int *)b;

  ++comparisons;
  return *ai - *bi;
}

// An input for which every pivot is about the smallest element, so that the
// quicksort uses up its depth: the comparison decides the order of the
// elements only when it is asked, after M. D. McIlroy, "A Killer Adversary for
// Quicksort" (1999).

#define LARGE 2000

static int slow_keys[LARGE];
static int next_key;
static int candidate;

static int compare_undecided(const void *a, const void *b) {
  const int x = *(const int *)a;
  const int y = *(const int *)b;

  if (slow_keys[x] == LARGE && slow_keys[y] == LARGE) {
    slow_keys[x == candidate ? x : y] = next_key++;
  }
  if (slow_keys[x] == LARGE) {
    candidate = x;
  } else if (slow_keys[y] == LARGE) {
    candidate = y;
  }
  return slow_keys[x] - slow_keys[y];
}

static void make_slow_keys(void) {
  static int order[LARGE];

  for (int i = 0; i < LARGE; ++i) {
    order[i] = i;
    slow_keys[i] = LARGE;
  }
  backtrace_qsort(order, LARGE, sizeof order[0], compare_undecided);
}

// Sort elements of WORDS ints: a key, the index in KEYS, and further ones that
// follow from the index.  Returns whether they are in order and complete.

#define MAX_WORDS 6

// Quicksort may use up its depth, twice the logarithm of LARGE, with a
// comparison of every element for each level; heapsort then needs about as
// many again. Without the change to heapsort, the slow keys need about
// LARGE * LARGE / 4 = 1000000.
#define MAX_COMPARISONS ((size_t)LARGE * 4 * 11)

static int sorts_large(const int *keys, size_t words) {
  static int elements[LARGE * MAX_WORDS];
  static char seen[LARGE];

  memset(seen, 0, sizeof seen);
  for (int i = 0; i < LARGE; ++i) {
    int *element = &elements[(size_t)i * words];
    element[0] = keys[i];
    for (size_t word = 1; word < words; ++word) {
      element[word] = i * (int)word;
    }
  }
  comparisons = 0;
  backtrace_qsort(elements, LARGE, words * sizeof(int), compare);
  if (comparisons > MAX_COMPARISONS) {
    fprintf(stderr, "%zu comparisons\n", comparisons);
    return 0;
  }
  for (int i = 0; i < LARGE; ++i) {
    const int *element = &elements[(size_t)i * words];
    const int index = element[1];
    if (i > 0 && element[0] < element[-(ptrdiff_t)words]) {
      return 0;
    }
    if (index < 0 || index >= LARGE || seen[index] ||
        element[0] != keys[index]) {
      return 0;
    }
    seen[index] = 1;
    for (size_t word = 2; word < words; ++word) {
      if (element[word] != index * (int)word) {
        return 0;
      }
    }
  }
  return 1;
}

static int test_large(void) {
  // The library swaps words if the size is a multiple of theirs, else bytes.
  static const size_t sizes[] = {2, 3, 6};
  static int mixed_keys[LARGE];
  int failures = 0;

  make_slow_keys();
  for (int i = 0; i < LARGE; ++i) {
    mixed_keys[i] = i * 7919 % 1000;  // Each one twice.
  }
  for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; ++i) {
    if (!sorts_large(mixed_keys, sizes[i])) {
      fprintf(stderr, "mixed keys, %d words: failed\n", (int)sizes[i]);
      ++failures;
    }
    if (!sorts_large(slow_keys, sizes[i])) {
      fprintf(stderr, "slow keys, %d words: failed\n", (int)sizes[i]);
      ++failures;
    }
  }
  return failures;
}

int main(int argc ATTRIBUTE_UNUSED, char **argv ATTRIBUTE_UNUSED) {
  // What is tested: backtrace_qsort() on small arrays that are sorted,
  //   reversed, mixed or have equal elements; and on large ones with elements
  //   of several sizes, also in an order that is slow for a quicksort, for
  //   which it changes to a heapsort.
  // Success criteria: each array is in ascending order afterwards, its
  //   elements are still complete, and no large one needs more comparisons
  //   than a multiple of n log n.
  // Why it matters: the symbol tables are searched by bisection; an array
  //   that is not sorted gives wrong names without an error.
  int failures;
  size_t i;
  int a[MAX];

  failures = 0;
  for (i = 0; i < sizeof tests / sizeof tests[0]; i++) {
    memcpy(a, tests[i].input, tests[i].count * sizeof(int));
    backtrace_qsort(a, tests[i].count, sizeof(int), compare);
    if (memcmp(a, tests[i].output, tests[i].count * sizeof(int)) != 0) {
      size_t j;

      fprintf(stderr, "test %d failed:", (int)i);
      for (j = 0; j < tests[i].count; j++) {
        fprintf(stderr, " %d", a[j]);
      }
      fprintf(stderr, "\n");
      ++failures;
    }
  }

  failures += test_large();

  exit(failures > 0 ? EXIT_FAILURE : EXIT_SUCCESS);
}
