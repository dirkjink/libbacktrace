// SPDX-FileCopyrightText: 2017-2026 Free Software Foundation, Inc.
//
// SPDX-License-Identifier: BSD-3-Clause

// Test for libbacktrace storage allocation stress handling (p2).

// This file intentionally written without any #include's

extern int f3(int, int);
extern int f2(int);

int f2(int x) {
  // Returning a value here and elsewhere avoids a tailcall which
  // would mess up the backtrace.
  return f3(x, __LINE__) + 3;
}
