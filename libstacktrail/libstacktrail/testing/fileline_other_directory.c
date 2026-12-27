// SPDX-FileCopyrightText: 2017-2026 Free Software Foundation, Inc.
//
// SPDX-License-Identifier: BSD-3-Clause

// The functions of fileline.test.c that are in another directory.

// This file intentionally written without any #include's

extern int full_inner(int x, int line);
extern int full_middle(int x);

int full_middle(int x) {
  // Returning a value here and elsewhere avoids a tailcall which
  // would mess up the backtrace.
  return full_inner(x, __LINE__) + 3;
}
