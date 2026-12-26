// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Header for test functions for libstacktrail library.

#pragma once

#include <libstacktrail/stacktrail.h>

#include <stddef.h>
#include <stdint.h>

#ifndef ATTRIBUTE_UNUSED
#  define ATTRIBUTE_UNUSED __attribute__((__unused__))
#endif

// Keep the compiler from cloning or otherwise changing a function based on
// its callers.  With LTO it would rename functions that the tests look
// for.

// GCC has noipa and noclone, Clang optnone.
#if __has_attribute(noipa)
#  define ATTRIBUTE_NOIPA __attribute__((noipa))
#else
#  define ATTRIBUTE_NOIPA
#endif
#if __has_attribute(noclone)
#  define ATTRIBUTE_NOCLONE __attribute__((noclone))
#else
#  define ATTRIBUTE_NOCLONE
#endif
#if __has_attribute(optnone)
#  define ATTRIBUTE_OPTNONE __attribute__((optnone))
#else
#  define ATTRIBUTE_OPTNONE
#endif

// Used to collect backtrace info.  The names are copies, which stay in memory
// until the program ends.

struct info {
  char *filename;
  int lineno;
  char *function;
};

// Passed to backtrace callback function.

struct bdata {
  struct info *all;
  size_t index;
  size_t max;
  int failed;
};

// Passed to stacktrail_simple callback function.

struct sdata {
  uintptr_t *addrs;
  size_t index;
  size_t max;
  int failed;
};

// Passed to stacktrail_syminfo callback function.  The name is a copy, which
// stays in memory until the program ends.

struct symdata {
  const char *name;
  uintptr_t val, size;
  int failed;
};

// The additional info of a frame from a state with STACKTRAIL_FLAG_MOREDATA.

struct mdinfo {
  int decl_lineno;
};

// Passed to backtrace callback function with such a state.

struct mddata {
  struct bdata bdata;
  struct mdinfo *mdall;
};

// The backtrace state.

extern void *state;

// The number of failures.

extern int failures;

extern const char *base(const char *p);
extern void check(const char *name, int index, const struct info *all,
                  int want_lineno, const char *want_function,
                  const char *want_file, int *failed);
extern int callback_one(void *vdata, uintptr_t pc, const char *filename,
                        int lineno, const char *function);
extern void error_callback_one(void *vdata, const char *msg, int errnum);
extern int callback_two(void *vdata, uintptr_t pc);
extern void error_callback_two(void *vdata, const char *msg, int errnum);
extern void callback_three(void *vdata, uintptr_t pc, const char *symname,
                           uintptr_t symval, uintptr_t symsize);
extern void error_callback_three(void *vdata, const char *msg, int errnum);
extern void error_callback_create(void *data, const char *msg, int errnum);

// The backtrace callback function for a state with STACKTRAIL_FLAG_MOREDATA.
// VDATA leads to a struct mddata.
extern int md_callback_one(void *vdata, uintptr_t pc, const char *filename,
                           int lineno, const char *function);

// An error callback that does nothing.
extern void ignore_error(void *data, const char *msg, int errnum);

// Prints a line with PASS or FAIL and TEST, and counts a failure if PASSED is
// 0.
extern void check_that(const char *test, int passed);

// Checks with check_that() that stacktrail_syminfo() finds the variable NAME at
// VARIABLE with SIZE.  CALLBACK must fill in the struct symdata.
extern void check_variable(const char *name, const void *variable, size_t size,
                           stacktrail_syminfo_callback callback);
