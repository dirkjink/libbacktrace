// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/testing/failing_mmap.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

// More requests for memory than reading the DLL takes.
enum { MAX_REQUESTS = 256 };

static HMODULE load(const char *path) {
  HMODULE module = LoadLibraryA(path);

  if (module == NULL) {
    fprintf(stderr, "LoadLibrary: error %lu\n", GetLastError());
    exit(EXIT_FAILURE);
  }
  return module;
}

static uintptr_t function_in(HMODULE module) {
  return (uintptr_t)GetProcAddress(module, "loaded_module_function");
}

static struct lookup look_up(struct stacktrail_state *test_state,
                             uintptr_t address) {
  struct lookup result;

  memset(&result, 0, sizeof result);
  (void)stacktrail_syminfo(test_state, address, lookup_on_symbol,
                           lookup_on_error, &result);
  return result;
}

static int has_function(const struct lookup *result) {
  return result->has_name &&
         strcmp(result->name, "loaded_module_function") == 0;
}

// A state that has read all modules, and that has no memory left.
static struct stacktrail_state *state_without_memory(const char *program) {
  struct stacktrail_state *const test_state = stacktrail_create_state(
      program, STACKTRAIL_FLAG_THREADED, error_callback_create, NULL);
  struct lookup result;

  if (test_state == NULL) {
    exit(EXIT_FAILURE);
  }
  result = look_up(test_state,
                   (uintptr_t)GetProcAddress(GetModuleHandleA("kernel32.dll"),
                                             "GetTickCount"));
  check_that("first lookup", result.calls == 1);
  use_up_memory(test_state);
  return test_state;
}

// Each request for memory fails in turn while the DLL is read, and with it all
// that follow.
static void test_one_dll(const char *program) {
  int is_short = 1;

  for (int count = 0; is_short && count < MAX_REQUESTS; ++count) {
    struct stacktrail_state *const test_state = state_without_memory(program);
    HMODULE module = load(LIBSTACKTRAIL_TEST_DLL);
    const uintptr_t address = function_in(module);
    const int first = get_nr_mmaps();
    struct lookup result;

    set_mmap_fails_after(count);
    result = look_up(test_state, address);
    is_short = get_nr_mmaps() - first > count;
    if (count == 0) {
      check_that("without memory, the DLL is not read",
                 is_short && !has_function(&result));
    }
    set_mmap_fails(0);
    result = look_up(test_state, address);
    check_symbol("with memory, the next lookup finds the function", &result,
                 "loaded_module_function", address);
    (void)FreeLibrary(module);
  }
  check_that("the last lookup had enough memory", !is_short);
}

// So many DLLs that the library has to list all modules.
static void test_many_dlls(const char *program) {
  struct stacktrail_state *const test_state = state_without_memory(program);
  char path[1024];
  struct lookup result;
  HMODULE module;

  (void)snprintf(path, sizeof path, "%s.other.dll", program);
  check_that("copy the DLL", CopyFileA(LIBSTACKTRAIL_TEST_DLL, path, FALSE));
  module = load(path);
  for (int i = 0; i < 300; ++i) {
    (void)FreeLibrary(load(LIBSTACKTRAIL_TEST_DLL));
  }
  result = look_up(test_state, function_in(module));
  check_that("without memory, the modules are not listed",
             !has_function(&result));
  set_mmap_fails(0);
  result = look_up(test_state, function_in(module));
  check_symbol("with memory, they are", &result, "loaded_module_function",
               function_in(module));
  (void)FreeLibrary(module);
  (void)DeleteFileA(path);
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: a DLL that is loaded after the first lookup of a state with
  //   the flag THREADED, when there is not enough memory to read it: each
  //   request for memory fails in turn, and with it all that follow. Then the
  //   same with so many DLLs that the library lists all modules.
  // Success criteria: without memory, the function in the DLL has no name; the
  //   next lookup with memory finds it, wherever the first one has stopped.
  // Why it matters: the library notes which DLLs it has read. If it noted one
  //   that it could not read, a short lack of memory would take the names in
  //   that DLL away for the rest of the program.
  test_one_dll(argv[0]);
  test_many_dlls(argv[0]);
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
