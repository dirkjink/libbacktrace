// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/stacktrail.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <process.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

enum { LOADERS = 4, READERS = 4, ROUNDS = 40, PATIENCE = 120000 };

static struct stacktrail_state *shared_state;
static uintptr_t system_function;

struct worker {
  char path[1024];  // Of its copy of the DLL.
  int errors;
};

static struct lookup look_up(uintptr_t address) {
  struct lookup result;

  memset(&result, 0, sizeof result);
  (void)stacktrail_syminfo(shared_state, address, lookup_on_symbol,
                           lookup_on_error, &result);
  return result;
}

static unsigned __stdcall load_and_look_up(void *data) {
  struct worker *worker = data;

  for (int i = 0; i < ROUNDS; ++i) {
    HMODULE module = LoadLibraryA(worker->path);
    struct lookup result;
    uintptr_t address;

    if (module == NULL) {
      ++worker->errors;
      continue;
    }
    address = (uintptr_t)GetProcAddress(module, "loaded_module_function");
    result = look_up(address);
    if (result.calls != 1 || result.errors != 0 || !result.has_name ||
        strcmp(result.name, "loaded_module_function") != 0 ||
        result.value != address) {
      ++worker->errors;
    }
    (void)FreeLibrary(module);
  }
  return 0;
}

static unsigned __stdcall look_up_only(void *data) {
  struct worker *worker = data;

  for (int i = 0; i < 10 * ROUNDS; ++i) {
    const struct lookup result = look_up(system_function);

    if (result.calls != 1 || result.errors != 0) {
      ++worker->errors;
    }
  }
  return 0;
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: several threads load and unload DLLs, each its own copy,
  //   and look a function of it up, while others look up only; all with one
  //   state.
  // Success criteria: each thread finds the function of the DLL that it has
  //   just loaded, no lookup reports an error, and all threads end.
  // Why it matters: Windows tells the library about a DLL under the lock of the
  //   loader, which a lookup needs, too. Waiting for each other would hang the
  //   program, and a DLL that is missed has no names.
  static struct worker workers[LOADERS + READERS];
  HANDLE threads[LOADERS + READERS];
  struct lookup result;
  char path[1000];
  int errors = 0;

  system_function = (uintptr_t)GetProcAddress(GetModuleHandleA("kernel32.dll"),
                                              "GetTickCount");
  object_file_path(path, sizeof path, argv[0]);
  memset(&result, 0, sizeof result);
  shared_state = stacktrail_create_state(argv[0], STACKTRAIL_FLAG_THREADED,
                                         lookup_on_error, &result);
  result = look_up(system_function);
  check_that("first lookup", result.calls == 1);

  for (int i = 0; i < LOADERS + READERS; ++i) {
    struct worker *worker = &workers[i];

    if (i < LOADERS) {
      (void)snprintf(worker->path, sizeof worker->path, "%s-%d.dll", path, i);
      if (!CopyFileA(LIBSTACKTRAIL_TEST_DLL, worker->path, FALSE)) {
        fprintf(stderr, "CopyFile: error %lu\n", GetLastError());
        return EXIT_FAILURE;
      }
    }
    threads[i] = (HANDLE)_beginthreadex(
        NULL, 0, i < LOADERS ? load_and_look_up : look_up_only, worker, 0,
        NULL);
    if (threads[i] == NULL) {
      perror("_beginthreadex");
      return EXIT_FAILURE;
    }
  }

  if (WaitForMultipleObjects(LOADERS + READERS, threads, TRUE, PATIENCE) ==
      WAIT_TIMEOUT) {
    fprintf(stderr, "FAIL: the threads wait for each other\n");
    (void)fflush(NULL);
    // A normal end would need the lock of the loader.
    (void)TerminateProcess(GetCurrentProcess(), EXIT_FAILURE);
  }
  for (int i = 0; i < LOADERS + READERS; ++i) {
    (void)CloseHandle(threads[i]);
    errors += workers[i].errors;
    if (i < LOADERS) {
      (void)DeleteFileA(workers[i].path);
    }
  }
  check_that("each thread finds the function of its DLL", errors == 0);
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
