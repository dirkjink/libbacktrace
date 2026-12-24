// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libbacktrace/testing/object_file.h>

#include <libbacktrace/backtrace.h>
#include <libbacktrace/testing/testlib.h>

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void put_bytes(struct object_file *file, const void *bytes,
                      size_t size) {
  assert(size <= sizeof file->data - file->size);
  memcpy(file->data + file->size, bytes, size);
  file->size += size;
}

void object_file_put(struct object_file *file, uint64_t value, size_t width) {
  const uint8_t value8 = (uint8_t)value;
  const uint16_t value16 = (uint16_t)value;
  const uint32_t value32 = (uint32_t)value;

  switch (width) {
    case 1:
      put_bytes(file, &value8, width);
      break;
    case 2:
      put_bytes(file, &value16, width);
      break;
    case 4:
      put_bytes(file, &value32, width);
      break;
    default:
      assert(width == 8);
      put_bytes(file, &value, width);
      break;
  }
}

void object_file_put_text(struct object_file *file, const char *text,
                          size_t width) {
  const size_t length = strlen(text);

  assert(length <= width);
  put_bytes(file, text, length);
  object_file_pad(file, file->size + (width - length));
}

void object_file_pad(struct object_file *file, size_t size) {
  assert(size >= file->size && size <= sizeof file->data);
  memset(file->data + file->size, 0, size - file->size);
  file->size = size;
}

static void on_error(void *data, const char *message,
                     int errnum ATTRIBUTE_UNUSED) {
  struct lookup *result = data;

  ++result->errors;
  (void)snprintf(result->message, sizeof result->message, "%s", message);
}

static void set_name(struct lookup *result, const char *name) {
  ++result->calls;
  result->has_name = name != NULL;
  (void)snprintf(result->name, sizeof result->name, "%s",
                 name == NULL ? "" : name);
}

static void on_symbol(void *data, uintptr_t address ATTRIBUTE_UNUSED,
                      const char *name, uintptr_t value, uintptr_t size) {
  struct lookup *result = data;

  set_name(result, name);
  result->value = value;
  result->size = size;
}

static int on_line(void *data, uintptr_t pc ATTRIBUTE_UNUSED,
                   const char *filename ATTRIBUTE_UNUSED,
                   int line ATTRIBUTE_UNUSED, const char *function) {
  set_name(data, function);
  return 0;
}

static struct lookup look_up(const char *path, uintptr_t address, int line) {
  struct lookup result;
  struct backtrace_state *file_state;

  memset(&result, 0, sizeof result);
  file_state = backtrace_create_state(path, 0, on_error, &result);
  assert(file_state != NULL);
  if (line) {
    (void)backtrace_pcinfo(file_state, address, on_line, on_error, &result);
  } else {
    (void)backtrace_syminfo(file_state, address, on_symbol, on_error, &result);
  }
  return result;
}

static void write_file(const struct object_file *file, const char *path) {
  FILE *stream = fopen(path, "wb");

  if (stream == NULL) {
    perror(path);
    exit(EXIT_FAILURE);
  }
  if (fwrite(file->data, 1, file->size, stream) != file->size ||
      fclose(stream) != 0) {
    perror(path);
    exit(EXIT_FAILURE);
  }
}

struct lookup object_file_syminfo(const struct object_file *file,
                                  const char *path, uintptr_t address) {
  struct lookup result;

  write_file(file, path);
  result = look_up(path, address, 0);
  (void)remove(path);
  return result;
}

struct lookup object_file_pcinfo(const struct object_file *file,
                                 const char *path, uintptr_t address) {
  struct lookup result;

  write_file(file, path);
  result = look_up(path, address, 1);
  (void)remove(path);
  return result;
}

struct lookup program_syminfo(const char *path, uintptr_t address) {
  return look_up(path, address, 0);
}

static void report(const char *test, int passed, const struct lookup *result) {
  printf("%s: %s\n", passed ? "PASS" : "FAIL", test);
  if (!passed) {
    fprintf(stderr, "%s: %d calls, name \"%s\", value %#llx, %d errors: %s\n",
            test, result->calls, result->name,
            (unsigned long long)result->value, result->errors, result->message);
    ++failures;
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

void check_error(const char *test, const struct lookup *result,
                 const char *message) {
  report(test,
         result->calls == 0 && result->errors == 1 &&
             strstr(result->message, message) != NULL,
         result);
}
