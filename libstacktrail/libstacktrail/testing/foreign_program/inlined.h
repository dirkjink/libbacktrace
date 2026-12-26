// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// Inline functions of the program in main.c, see there.  Included with quotes:
// the program is compiled without a path for headers.

#pragma once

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
