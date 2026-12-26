// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// A plugin with its own copy of the library, which
// pecoff/pecoff_unload.test.c loads and unloads. It does what a plugin does
// that knows nothing of the program: no file name, and the flag THREADED.

#include <libstacktrail/stacktrail.h>

#include <stddef.h>
#include <stdint.h>
#include <string.h>

struct expected {
  const char *name;
  int found;
};

static void on_symbol(void *data, uintptr_t pc, const char *symname,
                      uintptr_t symval, uintptr_t symsize) {
  struct expected *expected = data;

  (void)pc;
  (void)symval;
  (void)symsize;
  expected->found = symname != NULL && strcmp(symname, expected->name) == 0;
}

static void on_error(void *data, const char *msg, int errnum) {
  (void)data;
  (void)msg;
  (void)errnum;
}

// Return whether a new or, with IS_NEW 0, the last state finds the function
// NAME at ADDRESS.
__attribute__((dllexport)) int plugin_finds(int is_new, uintptr_t address,
                                            const char *name) {
  static struct stacktrail_state *state;
  struct expected expected = {name, 0};

  if (is_new) {
    state =
        stacktrail_create_state(NULL, STACKTRAIL_FLAG_THREADED, on_error, NULL);
  }
  if (state != NULL) {
    (void)stacktrail_syminfo(state, address, on_symbol, on_error, &expected);
  }
  return expected.found;
}
