// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Header for test functions for libbacktrace library.

#pragma once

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

// Used to collect backtrace info.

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

// Passed to backtrace_simple callback function.

struct sdata {
  uintptr_t *addrs;
  size_t index;
  size_t max;
  int failed;
};

// Passed to backtrace_syminfo callback function.

struct symdata {
  const char *name;
  uintptr_t val, size;
  int failed;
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

// The mean of TRIALS timings, more than two, without the lowest and the
// highest.
extern size_t average_time(const size_t *times, size_t trials);
