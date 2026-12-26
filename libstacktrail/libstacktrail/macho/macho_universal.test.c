// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// In a universal file: a header of 8 bytes, and 20 for each part.
enum { HEADER_SIZE = 8, PART_SIZE = 20, MODULE_SIZE_MAX = 1 << 20 };

static unsigned char module[MODULE_SIZE_MAX];

static size_t read_module(void) {
  static const unsigned char start[HEADER_SIZE] = {0xca, 0xfe, 0xba, 0xbe,
                                                   0,    0,    0,    2};
  FILE *file = fopen(LIBSTACKTRAIL_TEST_MODULE, "rb");
  size_t size = 0;

  if (file != NULL) {
    size = fread(module, 1, sizeof module, file);
    (void)fclose(file);
  }
  return size > HEADER_SIZE + (2 * PART_SIZE) && size < sizeof module &&
                 memcmp(module, start, sizeof start) == 0
             ? size
             : 0;
}

static void swap_parts(void) {
  unsigned char part[PART_SIZE];

  memcpy(part, module + HEADER_SIZE, PART_SIZE);
  memcpy(module + HEADER_SIZE, module + HEADER_SIZE + PART_SIZE, PART_SIZE);
  memcpy(module + HEADER_SIZE + PART_SIZE, part, PART_SIZE);
}

// Load a copy of the module and return the address of its function.
static uintptr_t load_copy(const char *path, size_t size) {
  FILE *file = fopen(path, "wb");
  void *handle;

  if (file == NULL) {
    perror(path);
    return 0;
  }
  if (fwrite(module, 1, size, file) != size) {
    perror(path);
  }
  (void)fclose(file);
  handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
  if (handle == NULL) {
    fprintf(stderr, "%s\n", dlerror());
    return 0;
  }
  return (uintptr_t)dlsym(handle, "universal_module_function");
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: a shared library with parts for two variants of the
  //   processor, such as arm64 and arm64e, is loaded twice: as it was built,
  //   and with its parts in the other order.
  // Success criteria: both times its function has its name and its start.
  // Why it matters: the parts have the same type of processor and differ in the
  //   subtype only. The first one is wrong in one of the two files, and its
  //   symbols would give other names.
  uintptr_t addresses[2];
  char paths[2][1024];
  char path[1000];
  const size_t size = read_module();

  check_that("module with two parts", size != 0);
  if (size == 0) {
    return EXIT_FAILURE;
  }
  object_file_path(path, sizeof path, argv[0]);
  for (size_t i = 0; i < 2; ++i) {
    (void)snprintf(paths[i], sizeof paths[i], "%s.%d", path, (int)i);
    addresses[i] = load_copy(paths[i], size);
    check_that("load the module", addresses[i] != 0);
    swap_parts();
  }
  // A state reads the modules at its first lookup.
  for (size_t i = 0; i < 2; ++i) {
    const struct lookup result = path_syminfo(argv[0], addresses[i]);

    check_symbol(i == 0 ? "module as built" : "module with swapped parts",
                 &result, "universal_module_function", addresses[i]);
  }
  for (size_t i = 0; i < 2; ++i) {
    object_file_remove(paths[i]);
  }
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
