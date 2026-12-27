// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// What the callbacks got.
struct module {
  int calls;
  int errors;
  uintptr_t addr;
  const char *filename;
  uintptr_t file_address;
};

static void on_module(void *data, uintptr_t addr, const char *filename,
                      uintptr_t file_address) {
  struct module *module = data;

  ++module->calls;
  module->addr = addr;
  module->filename = filename;
  module->file_address = file_address;
}

static void on_module_error(void *data, const char *msg ATTRIBUTE_UNUSED,
                            int errnum ATTRIBUTE_UNUSED) {
  struct module *module = data;

  ++module->errors;
}

static struct module module_of(struct stacktrail_state *test_state,
                               uintptr_t addr) {
  struct module module;

  memset(&module, 0, sizeof module);
  check_that("the return value",
             stacktrail_module(test_state, addr, on_module, on_module_error,
                               &module) == 1);
  check_that("one call for the address",
             module.calls == 1 && module.errors == 0 && module.addr == addr);
  return module;
}

static int variable = 1;

static int __attribute__((noinline)) ATTRIBUTE_NOIPA own_function(int value) {
  return value + variable;
}

// Look for the function in the file, as a reader of a crash report does.
static void check_file(const struct module *module) {
#if STACKTRAIL_SUPPORTS_FILE_ONLY
  struct lookup result;
  struct stacktrail_state *const file = stacktrail_create_state(
      module->filename, STACKTRAIL_FLAG_FILE_ONLY, error_callback_create, NULL);

  if (file == NULL) {
    check_that("create a state for the file", 0);
    return;
  }
  memset(&result, 0, sizeof result);
  (void)stacktrail_syminfo(file, module->file_address, lookup_on_symbol,
                           lookup_on_error, &result);
  check_symbol("the function in the file", &result, "own_function",
               module->file_address);

  memset(&result, 0, sizeof result);
  check_that("no modules of a single file",
             stacktrail_module(file, module->file_address, on_module,
                               lookup_on_error, &result) == 0);
  check_error("the error of a single file", &result, "single file");
  stacktrail_free_state(file, error_callback_create, NULL);
#else
  (void)module;
#endif
}

static void test_flags(const char *program, int flags) {
  struct stacktrail_state *const test_state =
      stacktrail_create_state(program, flags, error_callback_create, NULL);
  const uintptr_t function = (uintptr_t)own_function;
  struct module module;
  struct module other;

  if (test_state == NULL) {
    check_that("create a state", 0);
    return;
  }
  printf("flags %d\n", flags);
  module = module_of(test_state, function);
  check_that("the program", module.filename != NULL &&
                                strstr(module.filename, "module.test") != NULL);
  if (module.filename == NULL) {
    return;
  }
  check_file(&module);

  other = module_of(test_state, (uintptr_t)&variable);
  check_that("a variable of the program",
             other.filename != NULL &&
                 strcmp(other.filename, module.filename) == 0 &&
                 other.file_address - module.file_address ==
                     (uintptr_t)&variable - function);
  other = module_of(test_state, (uintptr_t)getenv);
  check_that("a function of the C library", other.filename != NULL);
  other = module_of(test_state, (uintptr_t)&other);
  check_that("the stack is no module",
             other.filename == NULL && other.file_address == 0);
  other = module_of(test_state, 0);
  check_that("the address 0", other.filename == NULL);
  other = module_of(test_state, UINTPTR_MAX);
  check_that("the last address", other.filename == NULL);
}

// The loader may keep the relative invocation name. Changing directories
// before the first lookup makes that name unusable.
static void test_relative_start(const char *absolute) {
  check_that("change the working directory", chdir("/") == 0);
  for (int automatic = 0; automatic <= 1; ++automatic) {
    struct stacktrail_state *const test_state = stacktrail_create_state(
        automatic ? NULL : absolute, 0, error_callback_create, NULL);
    check_that("create the program state", test_state != NULL);
    if (test_state != NULL) {
      const struct module module =
          module_of(test_state, (uintptr_t)own_function);

      check_that("an absolute module path after chdir",
                 module.filename != NULL && module.filename[0] == '/');
      if (module.filename != NULL) {
        check_file(&module);
      }
    }
  }
}

int main(int argc, char **argv) {
  // What is tested: stacktrail_module() with addresses of a function and a
  //   variable of this program, of the C library, and with some that are in no
  //   module, for each combination of the flags of the state.
  // Success criteria: the callback is called once; the module of the function
  //   is this program, and a state for that file finds the function at the
  //   address that the callback got; an address in no module has no name; a
  //   state for a single file gives an error. A relative start followed by
  //   chdir preserves a usable absolute path to the executable.
  // Why it matters: an address is only valid in one run of the program. With
  //   the module and the address in its file, another run, or another computer,
  //   can look up what crashed.
  check_that("the function to look for", own_function(1) == 2);
  if (argc == 2) {
    test_relative_start(argv[1]);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
  }
  for (int flags = 0; flags <= TEST_FLAGS_MAX; ++flags) {
    test_flags(argv[0], flags);
  }
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
