// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/stacktrail.h>
#include <libstacktrail/testing/instrumented_alloc.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

static struct stacktrail_state *follow_state;

static HMODULE load(void) {
  HMODULE module = LoadLibraryA(LIBSTACKTRAIL_TEST_DLL);

  if (module == NULL) {
    fprintf(stderr, "LoadLibrary: error %lu\n", GetLastError());
    exit(EXIT_FAILURE);
  }
  return module;
}

static struct lookup look_up(uintptr_t address) {
  struct lookup result;

  memset(&result, 0, sizeof result);
  (void)stacktrail_syminfo(follow_state, address, lookup_on_symbol,
                           lookup_on_error, &result);
  return result;
}

static void on_module(void *data, uintptr_t addr ATTRIBUTE_UNUSED,
                      const char *filename,
                      uintptr_t file_address ATTRIBUTE_UNUSED) {
  *(const char **)data = filename;
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: a DLL that is loaded after the first lookup of a state with
  //   the flag THREADED: when the library reads it, and what happens if it is
  //   unloaded before the next lookup or loaded again; and one that is loaded
  //   before more other ones than the library can note.
  // Success criteria: the library allocates nothing while Windows loads the
  //   DLL; the next lookup finds its function; a DLL that is gone is no error;
  //   the same one at the same address is not read again; the one before many
  //   others is found, and stacktrail_module() names it.
  // Why it matters: Windows calls the library while it holds the lock of the
  //   loader. Whoever allocates memory or opens a file there can wait for a
  //   thread that waits for that lock, and the program hangs.
  const uintptr_t system_function = (uintptr_t)GetProcAddress(
      GetModuleHandleA("kernel32.dll"), "GetTickCount");
  struct lookup result;
  HMODULE module;
  uintptr_t first_address;
  uintptr_t address;
  uint64_t count;
  HMODULE other;
  char other_path[1024];
  const char *module_name = NULL;

  memset(&result, 0, sizeof result);
  follow_state = stacktrail_create_state(argv[0], STACKTRAIL_FLAG_THREADED,
                                         lookup_on_error, &result);
  result = look_up(system_function);
  check_that("first lookup", result.calls == 1);

  // Unloaded before the next lookup.
  count = get_nr_allocs();
  module = load();
  check_that("unload the DLL", FreeLibrary(module));
  result = look_up(system_function);
  check_that("lookup after a DLL that is gone",
             result.calls == 1 && result.errors == 0);
  check_that("the DLL that is gone is not read", get_nr_allocs() == count);

  module = load();
  check_that("nothing is allocated while a DLL is loaded",
             get_nr_allocs() == count);
  first_address = (uintptr_t)GetProcAddress(module, "loaded_module_function");
  result = look_up(first_address);
  check_symbol("the next lookup finds the function", &result,
               "loaded_module_function", first_address);
  check_that("the next lookup reads the DLL", get_nr_allocs() > count);

  check_that("unload the DLL again", FreeLibrary(module));
  count = get_nr_allocs();
  module = load();
  address = (uintptr_t)GetProcAddress(module, "loaded_module_function");
  result = look_up(address);
  check_symbol("the DLL is loaded again", &result, "loaded_module_function",
               address);
  check_that("the same DLL at the same address is not read again",
             address != first_address || get_nr_allocs() == count);
  (void)FreeLibrary(module);

  // The one that is still loaded was noted first, and overwritten.
  (void)snprintf(other_path, sizeof other_path, "%s.other.dll", argv[0]);
  check_that("copy the DLL",
             CopyFileA(LIBSTACKTRAIL_TEST_DLL, other_path, FALSE));
  other = LoadLibraryA(other_path);
  check_that("load the copy", other != NULL);
  for (int i = 0; i < 300; ++i) {
    (void)FreeLibrary(load());
  }
  address = (uintptr_t)GetProcAddress(other, "loaded_module_function");
  result = look_up(address);
  check_symbol("DLL before 300 other ones", &result, "loaded_module_function",
               address);
  (void)stacktrail_module(follow_state, address, on_module, NULL, &module_name);
  check_that("the module of that DLL",
             module_name != NULL && strstr(module_name, ".other.dll") != NULL);
  (void)FreeLibrary(other);
  (void)DeleteFileA(other_path);
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
