// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/stacktrail.h>
#include <libstacktrail/testing/instrumented_alloc.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <process.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

// More allocations than reading the DLL takes.
enum { MAX_ALLOCS = 10000 };

// Let all allocations after COUNT further ones fail.
static void fail_after(uint64_t count) {
  set_fail_at_alloc(get_nr_allocs() + count + 1);
}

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

static void on_module(void *data, uintptr_t addr ATTRIBUTE_UNUSED,
                      const char *filename,
                      uintptr_t file_address ATTRIBUTE_UNUSED) {
  *(const char **)data = filename;
}

// Whether TEST_STATE finds the function at ADDRESS, its line and its module.
static int has_everything(struct stacktrail_state *test_state,
                          uintptr_t address) {
  struct lookup result = look_up(test_state, address);
  const char *module_name = NULL;

  if (!has_function(&result)) {
    return 0;
  }
  memset(&result, 0, sizeof result);
  (void)stacktrail_pcinfo(test_state, address, lookup_on_frame, lookup_on_error,
                          &result);
  if (result.calls != 1 || result.errors != 0 || result.frames[0].line == 0 ||
      strstr(result.frames[0].file, "loaded_module.c") == NULL) {
    return 0;
  }
  (void)stacktrail_module(test_state, address, on_module, NULL, &module_name);
  return module_name != NULL;
}

// Whether TEST_STATE finds the line of the function at ADDRESS in this file.
static int has_own_line(struct stacktrail_state *test_state,
                        uintptr_t address) {
  struct lookup result;

  memset(&result, 0, sizeof result);
  (void)stacktrail_pcinfo(test_state, address, lookup_on_frame, lookup_on_error,
                          &result);
  return result.calls == 1 && result.errors == 0 && result.frames[0].line > 0 &&
         strstr(result.frames[0].file, "pecoff_retry.test.c") != NULL;
}

// Threads that look up the same address with the same state at once.
enum { THREADS = 4, PATIENCE = 120000 };

struct worker {
  struct stacktrail_state *state;
  uintptr_t address;
  HANDLE gate;
  int has_everything;
};

static unsigned __stdcall look_up_in_thread(void *data) {
  struct worker *worker = data;

  (void)WaitForSingleObject(worker->gate, INFINITE);
  worker->has_everything = has_everything(worker->state, worker->address);
  return 0;
}

// Whether each of several threads finds everything at ADDRESS.
static int threads_have_everything(struct stacktrail_state *test_state,
                                   uintptr_t address) {
  struct worker workers[THREADS];
  HANDLE threads[THREADS];
  HANDLE gate = CreateEventA(NULL, TRUE, FALSE, NULL);
  int passed = 1;

  for (int i = 0; i < THREADS; ++i) {
    workers[i].state = test_state;
    workers[i].address = address;
    workers[i].gate = gate;
    workers[i].has_everything = 0;
    threads[i] = (HANDLE)_beginthreadex(NULL, 0, look_up_in_thread, &workers[i],
                                        0, NULL);
    if (threads[i] == NULL) {
      perror("_beginthreadex");
      exit(EXIT_FAILURE);
    }
  }
  (void)SetEvent(gate);
  if (WaitForMultipleObjects(THREADS, threads, TRUE, PATIENCE) ==
      WAIT_TIMEOUT) {
    fprintf(stderr, "FAIL: the threads do not end\n");
    (void)fflush(NULL);
    (void)TerminateProcess(GetCurrentProcess(), EXIT_FAILURE);
  }
  for (int i = 0; i < THREADS; ++i) {
    (void)CloseHandle(threads[i]);
    passed &= workers[i].has_everything;
  }
  (void)CloseHandle(gate);
  return passed;
}

// A state that has read all modules.
static struct stacktrail_state *used_state(const char *program) {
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
  return test_state;
}

// Each allocation fails in turn while the DLL is read, and with it all that
// follow.
static void test_one_dll(const char *program) {
  int is_short = 1;
  int has_only_name = 0;
  int is_kept = 1;
  int is_read_again = 1;

  for (uint64_t count = 0; is_short && count < MAX_ALLOCS; ++count) {
    struct stacktrail_state *const test_state = used_state(program);
    HMODULE module = load(LIBSTACKTRAIL_TEST_DLL);
    const uintptr_t address = function_in(module);
    struct lookup result;

    fail_after(count);
    result = look_up(test_state, address);
    is_short = at_fail_alloc_p();
    if (count == 0) {
      check_that("without memory, the DLL is not read",
                 is_short && !has_function(&result));
    }
    // Still without memory: what is there stays.
    if (is_short && has_function(&result)) {
      has_only_name |= !has_everything(test_state, address);
      result = look_up(test_state, address);
      is_kept &= has_function(&result);
    }
    set_fail_at_alloc(0);
    is_read_again &= has_everything(test_state, address);
    (void)FreeLibrary(module);
  }
  check_that("the last lookup had enough memory", !is_short);
  check_that("some lookups had only memory for the name", has_only_name);
  check_that("another lookup without memory loses no name", is_kept);
  check_that("with memory, the next lookup finds everything", is_read_again);
}

// The same as test_one_dll, but several threads read what is missing.
static void test_threads(const char *program) {
  int is_short = 1;
  int nr_partly_read = 0;
  int passed = 1;

  for (uint64_t count = 0; is_short && count < MAX_ALLOCS; count += 20) {
    struct stacktrail_state *const test_state = used_state(program);
    HMODULE module = load(LIBSTACKTRAIL_TEST_DLL);
    const uintptr_t address = function_in(module);
    struct lookup result;

    fail_after(count);
    result = look_up(test_state, address);
    is_short = at_fail_alloc_p();
    set_fail_at_alloc(0);
    nr_partly_read += is_short && has_function(&result);
    passed &= threads_have_everything(test_state, address);
    (void)FreeLibrary(module);
  }
  check_that("threads had to complete a DLL", nr_partly_read > 0);
  check_that("each thread finds everything", passed);
}

static struct stacktrail_state *new_state(const char *program, int flags) {
  struct stacktrail_state *const test_state =
      stacktrail_create_state(program, flags, error_callback_create, NULL);

  if (test_state == NULL) {
    exit(EXIT_FAILURE);
  }
  return test_state;
}

// The first lookup of a state, which reads the program and all DLLs, one of
// them the DLL of the test, with memory for only some of the allocations.
static void test_first_lookup(const char *program, int flags) {
  enum { SAMPLES = 20, STEP = 20 };
  HMODULE module = load(LIBSTACKTRAIL_TEST_DLL);
  const uintptr_t address = function_in(module);
  const uintptr_t own_address = (uintptr_t)used_state;
  uint64_t dll_allocs = get_nr_allocs();
  uint64_t all_allocs;
  int nr_without_dll = 0;
  int nr_only_name = 0;
  int is_reported = 1;
  int is_read_again = 1;

  // The DLL of the test was loaded last, so it is read last.
  (void)stacktrail_syminfo(
      stacktrail_create_state(LIBSTACKTRAIL_TEST_DLL, flags,
                              error_callback_create, NULL),
      address, lookup_on_symbol, NULL, &(struct lookup){0});
  dll_allocs = get_nr_allocs() - dll_allocs;
  all_allocs = get_nr_allocs();
  (void)look_up(new_state(program, flags), address);
  all_allocs = get_nr_allocs() - all_allocs;

  for (uint64_t count = 0; count < all_allocs;
       count +=
       count + dll_allocs < all_allocs ? (all_allocs / SAMPLES) + 1 : STEP) {
    struct stacktrail_state *const test_state = new_state(program, flags);
    struct lookup result;

    fail_after(count);
    result = look_up(test_state, address);
    set_fail_at_alloc(0);
    is_reported &= result.errors > 0;
    if (result.calls == 0) {
      // Without the names of the program, the state is of no use.
      continue;
    }
    if (!has_function(&result)) {
      ++nr_without_dll;
    }
    is_read_again &= has_everything(test_state, address) &&
                     has_own_line(test_state, own_address);
    nr_only_name += has_function(&result);
  }
  check_that("the lack of memory is reported", is_reported);
  check_that("some first lookups did not find the DLL", nr_without_dll > 0);
  check_that("some had only a part of it", nr_only_name > 0);
  check_that("the next lookup finds everything", is_read_again);
  (void)FreeLibrary(module);
}

// So many DLLs that the library has to list all modules.
static void test_many_dlls(const char *program) {
  struct stacktrail_state *const test_state = used_state(program);
  char path[1024];
  struct lookup result;
  HMODULE module;

  (void)snprintf(path, sizeof path, "%s.other.dll", program);
  check_that("copy the DLL", CopyFileA(LIBSTACKTRAIL_TEST_DLL, path, FALSE));
  module = load(path);
  for (int i = 0; i < 300; ++i) {
    (void)FreeLibrary(load(LIBSTACKTRAIL_TEST_DLL));
  }
  fail_after(0);
  result = look_up(test_state, function_in(module));
  check_that("without memory, the modules are not listed",
             !has_function(&result));
  set_fail_at_alloc(0);
  check_that("with memory, they are",
             has_everything(test_state, function_in(module)));
  (void)FreeLibrary(module);
  (void)DeleteFileA(path);
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: a DLL that is loaded after the first lookup of a state with
  //   the flag THREADED, when there is not enough memory to read it: each
  //   allocation fails in turn, and with it all that follow. Then the same with
  //   so many DLLs that the library lists all modules, and with several threads
  //   that read at once what is missing. At last, the first lookup of a state
  //   with too little memory for all modules, with and without that flag.
  // Success criteria: without memory, the function in the DLL has no name; the
  //   next lookup with memory finds its name, file, line and module, wherever
  //   the first one has stopped, also if that had read the names only. So does
  //   each of the threads. After a first lookup that had at least the names of
  //   the program, the next one also finds the lines of the program.
  // Why it matters: the library notes which DLLs it has read. If it noted one
  //   that it could not read, or only in part, a short lack of memory would
  //   take names or lines in that DLL away for the rest of the program.
  test_one_dll(argv[0]);
  test_many_dlls(argv[0]);
  test_threads(argv[0]);
  test_first_lookup(argv[0], 0);
  test_first_lookup(argv[0], STACKTRAIL_FLAG_THREADED);
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
