// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// Small object files that a test builds in memory, and what the public
// functions report for them. So the readers of all formats run on every
// platform.

#pragma once

#include <libbacktrace/backtrace.h>
#include <libbacktrace/backtrace_supported.h>

#include <stddef.h>
#include <stdint.h>

// The content of a file or of a section.
struct object_file {
  unsigned char data[8192];
  size_t size;
  int swap;  // Whether numbers have the other byte order than the host.
};

enum { MAX_FRAMES = 4, DAMAGE_DISTANCE = 0x30 };

// What the callbacks of a lookup got.
struct lookup {
  int calls;  // Symbols or frames.
  int errors;
  int has_name;
  char name[64];
  uintptr_t value;
  uintptr_t size;
  struct {
    char file[1024];  // A whole path: compilers put the build directory in.
    int line;
    char function[64];
  } frames[MAX_FRAMES];
  char message[256];  // Of the first error.
};

// Append VALUE with 1 to 8 bytes in the byte order of FILE. Readers of
// foreign formats expect the byte order of the machine they run on.
extern void object_file_put(struct object_file *file, uint64_t value,
                            size_t width);
extern void object_file_put_bytes(struct object_file *file, const void *bytes,
                                  size_t size);
// Append TEXT, filled with zero bytes up to WIDTH.
extern void object_file_put_text(struct object_file *file, const char *text,
                                 size_t width);
// Append TEXT with a zero byte and return its offset.
extern size_t object_file_put_string(struct object_file *file,
                                     const char *text);
// Append zero bytes up to the offset SIZE.
extern void object_file_pad(struct object_file *file, size_t size);
// Replace WIDTH bytes at OFFSET.
extern void object_file_set(struct object_file *file, size_t offset,
                            uint64_t value, size_t width);

// Callbacks for the public functions; the data is a struct lookup.
extern void lookup_on_error(void *data, const char *message, int errnum);
extern int lookup_on_frame(void *data, uintptr_t pc, const char *filename,
                           int line, const char *function);
extern void lookup_on_symbol(void *data, uintptr_t address, const char *name,
                             uintptr_t value, uintptr_t size);

// The path of a file "./<name of the program>.input" in PATH, for ARGV0.
extern void object_file_path(char *path, size_t size, const char *argv0);
// Write FILE to PATH, or remove PATH, which may be an empty directory.
extern void object_file_write(const struct object_file *file, const char *path);
extern void object_file_remove(const char *path);
extern void make_directory(const char *path);

// The flags of the states that the lookups below create: 1 for threads, 2
// for struct backtrace_moredata, 4 for the given file only. Only one thread
// uses a state.
extern void object_file_set_flags(int flags);
// Without threads, only the flags 0.
enum { TEST_FLAGS_MAX = BACKTRACE_SUPPORTS_THREADS ? 3 : 0 };
// The same for tests of a file; the bit 4 is not for the running program.
enum { FILE_FLAGS_MAX = BACKTRACE_SUPPORTS_THREADS ? 7 : 0 };

// Look ADDRESS up in the file PATH with a new state. With the path of the
// running program, this reads the loaded modules on Windows and macOS.
extern struct lookup path_syminfo(const char *path, uintptr_t address);
extern struct lookup path_pcinfo(const char *path, uintptr_t address);
// Write FILE to PATH, look ADDRESS up and remove PATH.
extern struct lookup object_file_syminfo(const struct object_file *file,
                                         const char *path, uintptr_t address);
extern struct lookup object_file_pcinfo(const struct object_file *file,
                                        const char *path, uintptr_t address);

// Damage FILE in every way of a list, one byte or the length at a time, and
// look ADDRESS and the symbol DAMAGE_DISTANCE behind it up. The result may be
// wrong; the lookup must end, and what it reports must be readable.
extern void object_file_damage(const struct object_file *file, const char *path,
                               uintptr_t address);
// The same with damage in the file OTHER in OTHER_PATH, to which PROGRAM leads.
// OTHER is in OTHER_PATH without damage afterwards.
extern void object_file_damage_other(const struct object_file *other,
                                     const char *other_path,
                                     const struct object_file *program,
                                     const char *path, uintptr_t address);
// Whether RESULT, the lookup with allocation NUMBER failing, has an error and
// nothing that the undisturbed lookup FULL has not: names, lines and frames may
// be missing, but not wrong. Prints what is not so.
extern int fails_well(const struct lookup *result, const struct lookup *full,
                      uint64_t number);
// Make each allocation of the lookups fail in turn, alone and with all behind
// it, in a library with testing/instrumented_alloc.c. Every failure must be
// reported and give no wrong result. Without a failure, there must be no error:
// one that is always there would hide that a failure is not reported. So a file
// with debug information only, for which HAS_SYMBOLS is 0, is not searched for
// a symbol.
extern void object_file_fail_allocations(const struct object_file *file,
                                         const char *path, uintptr_t address,
                                         int has_symbols);

// How many blocks of memory the lookup of a line of ADDRESS in FILE leaves, in
// such a library: views of the file count, and the state is always one.
extern uint64_t object_file_kept_blocks(const struct object_file *file,
                                        const char *path, uintptr_t address);
// Make each allocation of this lookup fail alone. Whether each time it leaves
// at most the state, or LEAST to MOST blocks, or as many as without a failure.
// Prints what is not so.
extern int object_file_keeps_little(const struct object_file *file,
                                    const char *path, uintptr_t address,
                                    uint64_t least, uint64_t most);

// Each check prints a line with PASS or FAIL and TEST, and counts a failure.

// Passes if RESULT is the symbol NAME (or no symbol, if NAME is NULL) with
// VALUE and without an error.
extern void check_symbol(const char *test, const struct lookup *result,
                         const char *name, uintptr_t value);
// The same for the innermost frame, or frame INDEX of COUNT frames.
extern void check_frame(const char *test, const struct lookup *result,
                        int index, int count, const char *file, int line,
                        const char *function);
// Passes if RESULT is one error with MESSAGE in its text.
extern void check_error(const char *test, const struct lookup *result,
                        const char *message);
// Passes if PASSED is not 0.
extern void check_that(const char *test, int passed);
