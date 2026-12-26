// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// The second source file of the program in main.c.

#include <libstacktrail/testing/foreign_program/inlined.h>

extern int second_file(int x);

// BEGIN same_name
static __attribute__((noinline)) int same_name(int x) {
  return x + shared_value;  // AT same_name_second
}
// END same_name

// BEGIN second_file
__attribute__((noinline)) int second_file(int x) {
  x = same_name(x);
  return inner(x);  // AT second_calls_inner
}
// END second_file
