// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libbacktrace/private/config.h>
#include <libbacktrace/testing/object_file.h>
#include <libbacktrace/testing/testlib.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

struct frames {
  struct lookup lookup;
  int right;
};

// The path of the file depends on the build directory.
static int on_module_frame(void *data, uintptr_t pc, const char *filename,
                           int line, const char *function) {
  struct frames *frames = data;

  if (filename != NULL && strstr(filename, "loaded_module.c") != NULL &&
      line > 0 && function != NULL &&
      strcmp(function, "loaded_module_function") == 0) {
    ++frames->right;
  }
  return lookup_on_frame(&frames->lookup, pc, filename, line, function);
}

static void check_module_function(const char *test,
                                  struct backtrace_state *module_state,
                                  uintptr_t address) {
  struct lookup result;
  struct frames frames;

  memset(&result, 0, sizeof result);
  (void)backtrace_syminfo(module_state, address, lookup_on_symbol,
                          lookup_on_error, &result);
  check_symbol(test, &result, "loaded_module_function", address);
  // LOOKUP comes first, so that the error callback can use the same data.
  memset(&frames, 0, sizeof frames);
  (void)backtrace_pcinfo(module_state, address, on_module_frame,
                         lookup_on_error, &frames);
  check_that(test, frames.right == 1 && frames.lookup.calls == 1 &&
                       frames.lookup.errors == 0);
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: addresses in DLLs, from a program without line numbers: in
  //   a DLL of the system, and in one with debug information that is loaded
  //   after the first lookup of one state and before that of another one.
  // Success criteria: the function in the DLL with debug information has its
  //   name, file and line in both states; an address in the DLL of the system
  //   does not get the name of a function of the program.
  // Why it matters: a program and its plugins come from different compilers;
  //   what one module lacks must not hide what another one has, and a wrong
  //   name is worse than none.
  const uintptr_t system_function = (uintptr_t)GetProcAddress(
      GetModuleHandleA("kernel32.dll"), "GetTickCount");
  struct backtrace_state *early;
  struct backtrace_state *late;
  struct lookup result;
  HMODULE module;
  uintptr_t address;

  memset(&result, 0, sizeof result);
  early = backtrace_create_state(argv[0], BACKTRACE_FLAG_THREADED,
                                 lookup_on_error, &result);
  (void)backtrace_syminfo(early, system_function, lookup_on_symbol,
                          lookup_on_error, &result);
  check_that("function of the system",
             result.calls == 1 && (!result.has_name ||
                                   strcmp(result.name, "GetTickCount") == 0));

  module = LoadLibraryA(LIBBACKTRACE_TEST_DLL);
  if (module == NULL) {
    fprintf(stderr, "LoadLibrary: error %lu\n", GetLastError());
    return EXIT_FAILURE;
  }
  address = (uintptr_t)GetProcAddress(module, "loaded_module_function");
  check_module_function("DLL loaded after the first lookup", early, address);
  late = backtrace_create_state(argv[0], 0, lookup_on_error, &result);
  check_module_function("DLL loaded before the first lookup", late, address);
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
