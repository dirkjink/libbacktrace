// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// Inline functions of the program in main.c, see there.

#ifndef LIBBACKTRACE_TESTING_FOREIGN_PROGRAM_INLINED_H_
#define LIBBACKTRACE_TESTING_FOREIGN_PROGRAM_INLINED_H_

// Every access to it leaves an instruction, also in optimized code.
extern volatile int shared_value;

// BEGIN inner
static inline __attribute__((always_inline)) int inner(int x) {
  return x + shared_value;  // AT inner
}
// END inner

// BEGIN middle
static inline __attribute__((always_inline)) int middle(int x) {
  shared_value = x;     // AT middle
  return inner(x ^ 3);  // AT middle_calls_inner
}
// END middle

#endif  // LIBBACKTRACE_TESTING_FOREIGN_PROGRAM_INLINED_H_
