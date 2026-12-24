// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// Replays inputs through a fuzz target in every test run, with any compiler:
// the empty input, then every file in the directories given on the command
// line, in sorted order. Linked in place of libFuzzer when the package is
// not built for fuzzing (docs/spec/testing.md, TEST-8). A broken invariant
// aborts, which fails the test. Reads directories with POSIX.
#include <dirent.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// libFuzzer's entry point, defined by the fuzz target; the name is fixed.
// NOLINTNEXTLINE(readability-identifier-naming)
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

// Reads the rest of file into a buffer that the caller frees; null if it
// cannot be read. The buffer is one byte larger than its content at least,
// so it is never null for an empty file.
static uint8_t *read_all(FILE *file, size_t *size) {
  size_t capacity = 4096;
  uint8_t *bytes = malloc(capacity);
  *size = 0;
  while (bytes != NULL) {
    *size += fread(bytes + *size, 1, capacity - *size, file);
    if (*size < capacity) {
      break;
    }
    capacity *= 2;
    uint8_t *larger = realloc(bytes, capacity);
    if (larger == NULL) {
      free(bytes);
    }
    bytes = larger;
  }
  if (bytes != NULL && ferror(file)) {
    free(bytes);
    return NULL;
  }
  return bytes;
}

// Replays one file; false if it cannot be read.
static bool replay(const char *directory, const char *name) {
  const size_t length = strlen(directory) + strlen(name) + 2;
  char *path = malloc(length);
  if (path == NULL) {
    return false;
  }
  (void)snprintf(path, length, "%s/%s", directory, name);
  FILE *file = fopen(path, "rb");
  free(path);
  if (file == NULL) {
    return false;
  }
  size_t size = 0;
  uint8_t *bytes = read_all(file, &size);
  (void)fclose(file);
  if (bytes == NULL) {
    return false;
  }
  // A copy of the exact size: AddressSanitizer then sees a read beyond the
  // input, which the larger buffer would hide.
  uint8_t *input = malloc(size > 0 ? size : 1);
  if (input == NULL) {
    free(bytes);
    return false;
  }
  memcpy(input, bytes, size);
  free(bytes);
  (void)LLVMFuzzerTestOneInput(input, size);
  free(input);
  return true;
}

static int is_input(const struct dirent *entry) {
  return strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0;
}

// Replays every file of a directory; false, with a message, if it is
// missing or empty or a file cannot be read.
static bool replay_directory(const char *directory) {
  struct dirent **entries = NULL;
  // Directory order differs between file systems; tests are deterministic.
  const int count = scandir(directory, &entries, is_input, alphasort);
  if (count < 0) {
    (void)fprintf(stderr, "no corpus directory %s\n", directory);
    return false;
  }
  bool ok = count > 0;
  if (!ok) {
    (void)fprintf(stderr, "corpus directory %s holds no file\n", directory);
  }
  for (int i = 0; i < count; ++i) {
    if (ok && !replay(directory, entries[i]->d_name)) {
      (void)fprintf(stderr, "cannot read %s/%s\n", directory,
                    entries[i]->d_name);
      ok = false;
    }
    free(entries[i]);
  }
  free((void *)entries);
  if (ok) {
    (void)printf("replayed %d corpus files of %s\n", count, directory);
  }
  return ok;
}

// A corpus that is missing, empty or unreadable fails the test: a renamed
// target or a forgotten corpus would otherwise replay nothing and pass.
int main(int argc, char **argv) {
  if (argc < 2) {
    (void)fputs("usage: <fuzz target> <corpus directory>...\n", stderr);
    return 2;
  }
  (void)LLVMFuzzerTestOneInput(NULL, 0);
  for (int i = 1; i < argc; ++i) {
    if (!replay_directory(argv[i])) {
      return 1;
    }
  }
  return 0;
}
