// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// Small object files that a test builds in memory, and what the public
// functions report for them. So the readers of all formats run on every
// platform.

#pragma once

#include <stddef.h>
#include <stdint.h>

struct object_file {
  unsigned char data[1024];
  size_t size;
};

// What the callbacks of a lookup got.
struct lookup {
  int calls;
  int errors;
  int has_name;
  char name[64];
  uintptr_t value;
  uintptr_t size;
  char message[256];
};

// Append VALUE with 1, 2, 4 or 8 bytes in the byte order of the host: the
// readers expect files of the machine they run on.
extern void object_file_put(struct object_file *file, uint64_t value,
                            size_t width);
// Append TEXT, filled with zero bytes up to WIDTH.
extern void object_file_put_text(struct object_file *file, const char *text,
                                 size_t width);
// Append zero bytes up to the offset SIZE.
extern void object_file_pad(struct object_file *file, size_t size);

// Write FILE to PATH, look ADDRESS up with a new state and remove PATH.
extern struct lookup object_file_syminfo(const struct object_file *file,
                                         const char *path, uintptr_t address);
extern struct lookup object_file_pcinfo(const struct object_file *file,
                                        const char *path, uintptr_t address);
// The same for the running program, which exists already.
extern struct lookup program_syminfo(const char *path, uintptr_t address);

// Count a failure and print TEST, unless RESULT is the symbol NAME (or no
// symbol, if NAME is NULL) with VALUE and without an error.
extern void check_symbol(const char *test, const struct lookup *result,
                         const char *name, uintptr_t value);
// Count a failure and print TEST, unless RESULT is one error with MESSAGE
// in its text.
extern void check_error(const char *test, const struct lookup *result,
                        const char *message);
