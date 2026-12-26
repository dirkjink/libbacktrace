// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/testing/object_file.h>

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/platform_config.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/testing/instrumented_alloc.h>
#include <libstacktrail/testing/testlib.h>

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef HAVE_WINDOWS_H
#  define WIN32_LEAN_AND_MEAN
#  include <windows.h>
#endif

static int state_flags;

void object_file_set_flags(int flags) { state_flags = flags; }

static struct lookup *lookup_of(void *data) {
  return (state_flags & STACKTRAIL_FLAG_MOREDATA) != 0
             ? ((const struct stacktrail_moredata *)data)->stacktrail_data
             : data;
}

void object_file_put_bytes(struct object_file *file, const void *bytes,
                           size_t size) {
  assert(size <= sizeof file->data - file->size);
  memcpy(file->data + file->size, bytes, size);
  file->size += size;
}

void object_file_set(struct object_file *file, size_t offset, uint64_t value,
                     size_t width) {
  const int is_big = LIBSTACKTRAIL_IS(ORDER_BIG) != (file->swap != 0);

  assert(width <= sizeof value && offset + width <= file->size);
  for (size_t i = 0; i < width; ++i) {
    const size_t shift = 8 * (is_big ? width - 1 - i : i);
    file->data[offset + i] = (unsigned char)(value >> shift);
  }
}

void object_file_put(struct object_file *file, uint64_t value, size_t width) {
  object_file_pad(file, file->size + width);
  object_file_set(file, file->size - width, value, width);
}

void object_file_put_text(struct object_file *file, const char *text,
                          size_t width) {
  const size_t length = strlen(text);

  assert(length <= width);
  object_file_put_bytes(file, text, length);
  object_file_pad(file, file->size + (width - length));
}

size_t object_file_put_string(struct object_file *file, const char *text) {
  const size_t offset = file->size;

  object_file_put_bytes(file, text, strlen(text) + 1);
  return offset;
}

void object_file_pad(struct object_file *file, size_t size) {
  assert(size >= file->size && size <= sizeof file->data);
  memset(file->data + file->size, 0, size - file->size);
  file->size = size;
}

void lookup_on_error(void *data, const char *message,
                     int errnum ATTRIBUTE_UNUSED) {
  struct lookup *result = data;

  if (result->errors == 0) {
    (void)snprintf(result->message, sizeof result->message, "%s", message);
  }
  ++result->errors;
}

int lookup_on_frame(void *data, uintptr_t pc ATTRIBUTE_UNUSED,
                    const char *filename, int line, const char *function) {
  struct lookup *result = lookup_of(data);

  if (result->calls < MAX_FRAMES) {
    const int i = result->calls;
    (void)snprintf(result->frames[i].file, sizeof result->frames[i].file, "%s",
                   filename == NULL ? "" : filename);
    result->frames[i].line = line;
    (void)snprintf(result->frames[i].function,
                   sizeof result->frames[i].function, "%s",
                   function == NULL ? "" : function);
  }
  ++result->calls;
  return 0;
}

void lookup_on_symbol(void *data, uintptr_t address ATTRIBUTE_UNUSED,
                      const char *name, uintptr_t value, uintptr_t size) {
  struct lookup *result = lookup_of(data);

  ++result->calls;
  result->has_name = name != NULL;
  (void)snprintf(result->name, sizeof result->name, "%s",
                 name == NULL ? "" : name);
  result->value = value;
  result->size = size;
}

void object_file_path(char *path, size_t size, const char *argv0) {
  const char *name = argv0;

  for (const char *p = argv0; *p != '\0'; ++p) {
    if (*p == '/' || *p == '\\') {
      name = p + 1;
    }
  }
  (void)snprintf(path, size, "./%s.input", name);
}

// Returns 1 on success, 0 on failure with the reason in errno.
static int try_write(const struct object_file *file, const char *path) {
  FILE *stream = fopen(path, "wb");

  if (stream == NULL) {
    return 0;
  }
  if (fwrite(file->data, 1, file->size, stream) != file->size) {
    const int reason = errno;

    (void)fclose(stream);
    errno = reason;
    return 0;
  }
  return fclose(stream) == 0;
}

void object_file_write(const struct object_file *file, const char *path) {
  int written = try_write(file, path);

#ifdef HAVE_WINDOWS_H
  // Another program, such as a virus scanner, can have the file open for a
  // moment; Windows then refuses to write it. Wait for up to 5 seconds.
  for (int i = 0; !written && i < 100; ++i) {
    Sleep(50);
    written = try_write(file, path);
  }
#endif
  if (!written) {
    perror(path);
    exit(EXIT_FAILURE);
  }
}

void object_file_remove(const char *path) { (void)remove(path); }

void make_directory(const char *path) {
  // MinGW has no lstat(), and a mkdir() without permissions.
#ifdef HAVE_LSTAT
  const int status = mkdir(path, 0700);
#else
  const int status = mkdir(path);
#endif
  if (status != 0 && errno != EEXIST) {
    perror(path);
    exit(EXIT_FAILURE);
  }
}

#ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC
// The blocks in use before the last state was created, and before it was freed.
static uint64_t blocks_before;
static uint64_t blocks_with_state;
#endif

static struct stacktrail_state *create_state(const char *path,
                                             struct lookup *result) {
#ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC
  blocks_before = get_nr_live_allocs();
#endif
  return stacktrail_create_state(path, state_flags, lookup_on_error, result);
}

// Free FILE_STATE if that is possible. So every test of a file also tests that
// nothing is left of it.
static void free_state(struct stacktrail_state *file_state) {
#ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC
  blocks_with_state = get_nr_live_allocs();
#endif
  if ((state_flags & STACKTRAIL_FLAG_FILE_ONLY) != 0) {
    struct lookup result;

    memset(&result, 0, sizeof result);
    stacktrail_free_state(file_state, lookup_on_error, &result);
    if (result.errors != 0) {
      check_that("free a state", 0);
    }
#ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC
    if (get_nr_live_allocs() != blocks_before) {
      check_that("no memory is left of a state", 0);
    }
#endif
  }
}

struct lookup path_syminfo(const char *path, uintptr_t address) {
  struct lookup result;
  struct stacktrail_state *file_state;

  memset(&result, 0, sizeof result);
  file_state = create_state(path, &result);
  if (file_state != NULL) {
    const int is_known = stacktrail_syminfo(
        file_state, address, lookup_on_symbol, lookup_on_error, &result);

    if (is_known != (result.calls == 1)) {
      check_that("stacktrail_syminfo returns whether it called back", 0);
    }
  }
  free_state(file_state);
  return result;
}

struct lookup path_pcinfo(const char *path, uintptr_t address) {
  struct lookup result;
  struct stacktrail_state *file_state;

  memset(&result, 0, sizeof result);
  file_state = create_state(path, &result);
  if (file_state != NULL) {
    (void)stacktrail_pcinfo(file_state, address, lookup_on_frame,
                            lookup_on_error, &result);
  }
  free_state(file_state);
  return result;
}

struct lookup object_file_syminfo(const struct object_file *file,
                                  const char *path, uintptr_t address) {
  struct lookup result;

  object_file_write(file, path);
  result = path_syminfo(path, address);
  object_file_remove(path);
  return result;
}

struct lookup object_file_pcinfo(const struct object_file *file,
                                 const char *path, uintptr_t address) {
  struct lookup result;

  object_file_write(file, path);
  result = path_pcinfo(path, address);
  object_file_remove(path);
  return result;
}

// Write FILE to FILE_PATH and look ADDRESS up in PATH.
static void look_up_damaged(const struct object_file *file,
                            const char *file_path, const char *path,
                            uintptr_t address) {
  struct lookup result;
  struct stacktrail_state *file_state;

  memset(&result, 0, sizeof result);
  object_file_write(file, file_path);
  file_state = create_state(path, &result);
  if (file_state != NULL) {
    (void)stacktrail_syminfo(file_state, address, lookup_on_symbol,
                             lookup_on_error, &result);
    (void)stacktrail_syminfo(file_state, address + DAMAGE_DISTANCE,
                             lookup_on_symbol, lookup_on_error, &result);
    (void)stacktrail_pcinfo(file_state, address, lookup_on_frame,
                            lookup_on_error, &result);
  }
  free_state(file_state);
}

static void damage(const struct object_file *file, const char *file_path,
                   const char *path, uintptr_t address) {
  struct object_file damaged = *file;

  for (size_t size = 0; size < file->size; ++size) {
    damaged.size = size;
    look_up_damaged(&damaged, file_path, path, address);
  }
  damaged.size = file->size;
  for (size_t i = 0; i < file->size; ++i) {
    const unsigned char byte = file->data[i];
    const unsigned char values[] = {0, 0xff, (unsigned char)(byte + 1),
                                    (unsigned char)(byte ^ 0x80)};
    for (size_t j = 0; j < sizeof values; ++j) {
      damaged.data[i] = values[j];
      look_up_damaged(&damaged, file_path, path, address);
    }
    damaged.data[i] = byte;
  }
}

void object_file_damage(const struct object_file *file, const char *path,
                        uintptr_t address) {
  damage(file, path, path, address);
  object_file_remove(path);
  check_that("damaged files", 1);
}

void object_file_damage_other(const struct object_file *other,
                              const char *other_path,
                              const struct object_file *program,
                              const char *path, uintptr_t address) {
  object_file_write(program, path);
  damage(other, other_path, path, address);
  object_file_write(other, other_path);
  object_file_remove(path);
  check_that("damaged files that a program leads to", 1);
}

#ifdef LIBSTACKTRAIL_TEST_FAILING_ALLOC

// Whether NAME is FULL or, if the directory is in a file that could not be
// read, the end of it.
static int is_file_name(const char *name, const char *full) {
  const size_t length = strlen(name);
  const size_t full_length = strlen(full);

  return strcmp(name, full) == 0 ||
         (length < full_length && full[full_length - length - 1] == '/' &&
          strcmp(full + (full_length - length), name) == 0);
}

// Whether RESULT has nothing that FULL has not. After a failure, names, lines
// and frames may be missing, but not wrong.
static int is_part_of(const struct lookup *result, const struct lookup *full) {
  if (result->has_name &&
      (strcmp(result->name, full->name) != 0 || result->value != full->value)) {
    return 0;
  }
  for (int i = 0; i < result->calls && i < MAX_FRAMES; ++i) {
    int known_line = result->frames[i].file[0] == '\0';
    int known_function = result->frames[i].function[0] == '\0';

    for (int j = 0; j < full->calls && j < MAX_FRAMES; ++j) {
      known_line |=
          is_file_name(result->frames[i].file, full->frames[j].file) &&
          (result->frames[i].line == full->frames[j].line ||
           result->frames[i].line == 0);
      known_function |=
          strcmp(result->frames[i].function, full->frames[j].function) == 0;
    }
    if (!known_line || !known_function) {
      return 0;
    }
  }
  return 1;
}

int fails_well(const struct lookup *result, const struct lookup *full,
               uint64_t number) {
  if (result->errors == 0) {
    fprintf(stderr, "allocation %llu fails without an error\n",
            (unsigned long long)number);
    return 0;
  }
  if (!is_part_of(result, full)) {
    fprintf(stderr, "allocation %llu fails with a wrong result\n",
            (unsigned long long)number);
    return 0;
  }
  return 1;
}

void object_file_fail_allocations(const struct object_file *file,
                                  const char *path, uintptr_t address,
                                  int has_symbols) {
  int passed = 1;

  object_file_write(file, path);
  for (int is_line = has_symbols ? 0 : 1; is_line <= 1; ++is_line) {
    struct lookup (*look_up)(const char *, uintptr_t) =
        is_line ? path_pcinfo : path_syminfo;
    const uint64_t first = get_nr_allocs();
    struct lookup full;
    uint64_t count;

    full = look_up(path, address);
    count = get_nr_allocs() - first;
    if (full.errors != 0 || full.calls == 0 || count == 0) {
      fprintf(stderr, "%s without a failing allocation: %d errors: %s\n",
              is_line ? "line" : "symbol", full.errors, full.message);
      passed = 0;
    }
    for (uint64_t i = 1; i <= count; ++i) {
      struct lookup result;

      set_fail_at_alloc(get_nr_allocs() + i);
      result = look_up(path, address);
      set_fail_at_alloc(0);
      passed &= fails_well(&result, &full, i);

      set_fail_only_at_alloc(get_nr_allocs() + i);
      result = look_up(path, address);
      set_fail_at_alloc(0);
      passed &= fails_well(&result, &full, i);
    }
  }
  object_file_remove(path);
  check_that("failing allocations are reported", passed);
}

uint64_t object_file_kept_blocks(const struct object_file *file,
                                 const char *path, uintptr_t address) {
  (void)object_file_pcinfo(file, path, address);
  return blocks_with_state - blocks_before;
}

int object_file_keeps_only(const struct object_file *file, const char *path,
                           uintptr_t address, const uint64_t *allowed,
                           size_t count) {
  const uint64_t first = get_nr_allocs();
  const uint64_t full = object_file_kept_blocks(file, path, address);
  const uint64_t allocs = get_nr_allocs() - first;
  int passed = 1;

  for (uint64_t i = 1; i <= allocs; ++i) {
    uint64_t kept;
    int known;

    set_fail_only_at_alloc(get_nr_allocs() + i);
    kept = object_file_kept_blocks(file, path, address);
    set_fail_at_alloc(0);
    known = kept <= 1 || kept == full;
    for (size_t j = 0; j < count; ++j) {
      known |= kept == allowed[j];
    }
    if (!known) {
      fprintf(stderr, "allocation %llu fails and %llu blocks are kept\n",
              (unsigned long long)i, (unsigned long long)kept);
      passed = 0;
    }
  }
  return passed;
}

#endif  // defined(LIBSTACKTRAIL_TEST_FAILING_ALLOC)

static void report(const char *test, int passed, const struct lookup *result) {
  check_that(test, passed);
  if (!passed) {
    fprintf(stderr, "%s: %d calls, symbol \"%s\", value %#llx, %d errors: %s\n",
            test, result->calls, result->name,
            (unsigned long long)result->value, result->errors, result->message);
    for (int i = 0; i < result->calls && i < MAX_FRAMES; ++i) {
      fprintf(stderr, "  %s:%d %s\n", result->frames[i].file,
              result->frames[i].line, result->frames[i].function);
    }
  }
}

void check_symbol(const char *test, const struct lookup *result,
                  const char *name, uintptr_t value) {
  const int same = name == NULL
                       ? !result->has_name
                       : result->has_name && strcmp(result->name, name) == 0 &&
                             result->value == value;

  report(test, result->calls == 1 && result->errors == 0 && same, result);
}

void check_frame(const char *test, const struct lookup *result, int index,
                 int count, const char *file, int line, const char *function) {
  report(test,
         result->errors == 0 && result->calls == count &&
             strcmp(result->frames[index].file, file) == 0 &&
             result->frames[index].line == line &&
             strcmp(result->frames[index].function, function) == 0,
         result);
}

void check_error(const char *test, const struct lookup *result,
                 const char *message) {
  report(test,
         result->calls == 0 && result->errors == 1 &&
             strstr(result->message, message) != NULL,
         result);
}
