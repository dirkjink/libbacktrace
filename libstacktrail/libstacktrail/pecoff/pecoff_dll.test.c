// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <process.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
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
                                  struct stacktrail_state *module_state,
                                  uintptr_t address) {
  struct lookup result;
  struct frames frames;

  memset(&result, 0, sizeof result);
  (void)stacktrail_syminfo(module_state, address, lookup_on_symbol,
                           lookup_on_error, &result);
  check_symbol(test, &result, "loaded_module_function", address);
  // LOOKUP comes first, so that the error callback can use the same data.
  memset(&frames, 0, sizeof frames);
  (void)stacktrail_pcinfo(module_state, address, on_module_frame,
                          lookup_on_error, &frames);
  check_that(test, frames.right == 1 && frames.lookup.calls == 1 &&
                       frames.lookup.errors == 0);
}

struct loading {
  struct lookup lookup;
  HMODULE module;
  int errors;
};

// The first error is for a module that the library has listed and cannot read.
static void load_on_error(void *data, const char *message ATTRIBUTE_UNUSED,
                          int errnum ATTRIBUTE_UNUSED) {
  struct loading *loading = data;

  if (loading->errors++ == 0) {
    loading->module = LoadLibraryA(LIBSTACKTRAIL_TEST_DLL);
  }
}

// A DLL is loaded while the first lookup of a state reads the others, as
// another thread could do it.
static void test_loading_during_first_lookup(const char *argv0) {
  struct stacktrail_state *module_state;
  struct loading loading;
  HMODULE module;
  char path[1024];
  char moved_path[1100];

  memset(&loading, 0, sizeof loading);
  object_file_path(path, sizeof path, argv0);
  (void)snprintf(moved_path, sizeof moved_path, "%s.moved", path);
  (void)DeleteFileA(moved_path);
  if (!CopyFileA(LIBSTACKTRAIL_TEST_DLL, path, FALSE)) {
    fprintf(stderr, "CopyFile: error %lu\n", GetLastError());
    exit(EXIT_FAILURE);
  }
  module = LoadLibraryA(path);
  check_that("load a DLL and rename its file",
             module != NULL && MoveFileA(path, moved_path));
  module_state = stacktrail_create_state(argv0, STACKTRAIL_FLAG_THREADED,
                                         load_on_error, &loading);
  (void)stacktrail_syminfo(module_state, (uintptr_t)module, lookup_on_symbol,
                           load_on_error, &loading);
  check_that("DLL loaded by the error callback",
             loading.errors > 0 && loading.module != NULL);
  if (loading.module != NULL) {
    check_module_function(
        "DLL loaded during the first lookup", module_state,
        (uintptr_t)GetProcAddress(loading.module, "loaded_module_function"));
    (void)FreeLibrary(loading.module);
  }
  (void)FreeLibrary(module);
  (void)DeleteFileA(moved_path);
}

// Load a copy of the test DLL with the name PATH, look its function up and
// remove the copy. Returns whether Windows could load it.
static int check_copy(const char *test, const wchar_t *path) {
  struct stacktrail_state *module_state;
  struct lookup result;
  HMODULE module;
  wchar_t original[MAX_PATH];

  (void)MultiByteToWideChar(CP_ACP, 0, LIBSTACKTRAIL_TEST_DLL, -1, original,
                            MAX_PATH);
  if (!CopyFileW(original, path, FALSE)) {
    fprintf(stderr, "CopyFile: error %lu\n", GetLastError());
    exit(EXIT_FAILURE);
  }
  module = LoadLibraryW(path);
  if (module != NULL) {
    const uintptr_t address =
        (uintptr_t)GetProcAddress(module, "loaded_module_function");

    memset(&result, 0, sizeof result);
    module_state = stacktrail_create_state(NULL, 0, lookup_on_error, &result);
    check_module_function(test, module_state, address);
    (void)FreeLibrary(module);
  }
  (void)DeleteFileW(path);
  return module != NULL;
}

enum { LONG_NAME = 200 };

// Characters of several languages, which no code page of Windows has together,
// and a path that is longer than MAX_PATH.
static void test_paths(void) {
  wchar_t directory[1024] = L"\\\\?\\";
  wchar_t path[2048];
  DWORD length;

  check_that("DLL with a name outside the code page",
             check_copy("name outside the code page",
                        L".\\pecoff_dll-\u0141\u03a9\u4e2d.dll"));

  length = GetCurrentDirectoryW(1024 - 4 - LONG_NAME - 2, directory + 4);
  if (length == 0 || length >= 1024 - 4 - LONG_NAME - 2) {
    fprintf(stderr, "GetCurrentDirectory: error %lu\n", GetLastError());
    exit(EXIT_FAILURE);
  }
  length += 4;
  directory[length++] = L'\\';
  for (int i = 0; i < LONG_NAME; ++i) {
    directory[length++] = L'd';
  }
  directory[length] = L'\0';
  (void)CreateDirectoryW(directory, NULL);
  (void)swprintf(path, sizeof path / sizeof path[0], L"%ls\\%ls.dll", directory,
                 directory + length - LONG_NAME);
  if (!check_copy("path longer than MAX_PATH", path)) {
    printf("UNSUPPORTED: Windows does not load a DLL with a long path\n");
  }
  (void)RemoveDirectoryW(directory);
}

// A copy of this program with such a name, which looks its own main() up.
static void test_program_path(void) {
  static const wchar_t copy[] = L".\\pecoff_dll-program-\u0141\u03a9\u4e2d.exe";
  wchar_t program[MAX_PATH];
  const DWORD length = GetModuleFileNameW(NULL, program, MAX_PATH);

  check_that("copy the program", length > 0 && length < MAX_PATH &&
                                     CopyFileW(program, copy, FALSE));
  check_that("program with a name outside the code page",
             _wspawnl(_P_WAIT, copy, copy, L"child", NULL) == 0);
  (void)DeleteFileW(copy);
}

// With NAME, the first argument, which cannot have the characters of the path,
// and without a name.
static int look_main_up(const char *name, int (*program)(int, char **)) {
  struct stacktrail_state *program_state;
  struct lookup result;

  for (int with_name = 0; with_name <= 1; ++with_name) {
    memset(&result, 0, sizeof result);
    program_state = stacktrail_create_state(with_name ? name : NULL, 0,
                                            lookup_on_error, &result);
    (void)stacktrail_syminfo(program_state, (uintptr_t)program,
                             lookup_on_symbol, lookup_on_error, &result);
    check_symbol("main of a program with such a name", &result, "main",
                 (uintptr_t)program);
  }
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

int main(int argc, char **argv) {
  // What is tested: addresses in DLLs, from a program without line numbers: in
  //   a DLL of the system, and in one with debug information that is loaded
  //   after the first lookup of one state, before that of another one, and
  //   during that of a third one; and a DLL and a program whose paths have
  //   characters outside the code page or are longer than MAX_PATH.
  // Success criteria: the function in the DLL with debug information has its
  //   name, file and line in all states; an address in the DLL of the system
  //   does not get the name of a function of the program.
  // Why it matters: a program and its plugins come from different compilers;
  //   what one module lacks must not hide what another one has, and a wrong
  //   name is worse than none.
  const uintptr_t system_function = (uintptr_t)GetProcAddress(
      GetModuleHandleA("kernel32.dll"), "GetTickCount");
  struct stacktrail_state *early;
  struct stacktrail_state *late;
  struct lookup result;
  HMODULE module;
  uintptr_t address;

  if (argc > 1) {
    return look_main_up(argv[0], main);
  }
  memset(&result, 0, sizeof result);
  early = stacktrail_create_state(argv[0], STACKTRAIL_FLAG_THREADED,
                                  lookup_on_error, &result);
  (void)stacktrail_syminfo(early, system_function, lookup_on_symbol,
                           lookup_on_error, &result);
  check_that("function of the system",
             result.calls == 1 && (!result.has_name ||
                                   strcmp(result.name, "GetTickCount") == 0));

  module = LoadLibraryA(LIBSTACKTRAIL_TEST_DLL);
  if (module == NULL) {
    fprintf(stderr, "LoadLibrary: error %lu\n", GetLastError());
    return EXIT_FAILURE;
  }
  address = (uintptr_t)GetProcAddress(module, "loaded_module_function");
  check_module_function("DLL loaded after the first lookup", early, address);
  late = stacktrail_create_state(argv[0], 0, lookup_on_error, &result);
  check_module_function("DLL loaded before the first lookup", late, address);
  (void)FreeLibrary(module);
  test_loading_during_first_lookup(argv[0]);
  test_paths();
  test_program_path();
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
