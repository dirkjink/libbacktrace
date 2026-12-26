// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

typedef int (*plugin_finds_function)(int is_new, uintptr_t address,
                                     const char *name);

static HMODULE load(const char *path) {
  HMODULE module = LoadLibraryA(path);

  if (module == NULL) {
    fprintf(stderr, "LoadLibrary %s: error %lu\n", path, GetLastError());
    exit(EXIT_FAILURE);
  }
  return module;
}

int main(void) {
  // What is tested: a plugin with its own copy of the library is unloaded, and
  //   the program goes on loading and unloading other DLLs. Several rounds,
  //   with two states of the plugin in each.
  // Success criteria: while it is loaded, both states of the plugin find a
  //   function of a DLL that was loaded after their first lookup, so Windows
  //   does call the plugin; the plugin is really unloaded; the program does
  //   not crash afterwards.
  // Why it matters: Windows calls the library for each loaded DLL. After the
  //   plugin is unloaded, that call would go to code that no longer exists and
  //   end a program that did nothing wrong.
  const uintptr_t system_function = (uintptr_t)GetProcAddress(
      GetModuleHandleA("kernel32.dll"), "GetTickCount");

  for (int round = 0; round < 3; ++round) {
    HMODULE plugin = load(LIBSTACKTRAIL_TEST_PLUGIN);
    HMODULE module;
    plugin_finds_function plugin_finds;
    FARPROC function = GetProcAddress(plugin, "plugin_finds");
    uintptr_t address;

    if (function == NULL) {
      fprintf(stderr, "GetProcAddress: error %lu\n", GetLastError());
      return EXIT_FAILURE;
    }
    memcpy(&plugin_finds, &function, sizeof plugin_finds);

    // The first lookup of a state registers it. The first state is not used
    // again: it must not be forgotten either.
    (void)plugin_finds(1, system_function, "");
    (void)plugin_finds(1, system_function, "");
    module = load(LIBSTACKTRAIL_TEST_DLL);
    address = (uintptr_t)GetProcAddress(module, "loaded_module_function");
    check_that("the plugin finds a DLL that was loaded later",
               plugin_finds(0, address, "loaded_module_function"));

    check_that("the plugin is unloaded",
               FreeLibrary(plugin) &&
                   GetModuleHandleA(LIBSTACKTRAIL_TEST_PLUGIN) == NULL);
    check_that("another DLL is unloaded", FreeLibrary(module));
    module = load(LIBSTACKTRAIL_TEST_DLL);
    check_that("another DLL is loaded and unloaded", FreeLibrary(module));
  }
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
