// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Print the current backtrace, one line per frame, like the sanitizers of GCC
// and Clang:
//
//     #0 0x401234 in function file.c:12
//     #1 0x401300 in symbol+0x1c (/path/program+0x1300)
//     #2 0x7f0000001400 in ??? (/path/library.so+0x1400)
//     #3 0x10 in ???

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>

#include <inttypes.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>

// Passed to callbacks.

struct print_data {
  // See stacktrail_init_own_data.
  struct stacktrail_moredata own;
  struct stacktrail_state *state;
  FILE *f;
  // The number of the next frame.
  int index;
  // Makes names readable, or NULL, and its argument.
  stacktrail_demangle_callback demangle;
  void *demangle_data;
  // The function of a frame without a line, or NULL, and whether the symbol
  // table has the frame, so that it was printed.
  const char *function;
  int is_printed;
};

static void init_print_data(struct print_data *pdata,
                            struct stacktrail_state *state, FILE *f,
                            stacktrail_demangle_callback demangle,
                            void *demangle_data) {
  stacktrail_init_own_data(&pdata->own);
  pdata->state = state;
  pdata->f = f;
  pdata->index = 0;
  pdata->demangle = demangle;
  pdata->demangle_data = demangle_data;
  pdata->function = NULL;
  pdata->is_printed = 0;
}

// NAME as it is printed.  NAME is not NULL.

static const char *readable_name(const struct print_data *pdata,
                                 const char *name) {
  const char *demangled = NULL;

  if (pdata->demangle != NULL) {
    demangled = pdata->demangle(pdata->demangle_data, name);
  }
  return demangled == NULL ? name : demangled;
}

// Print errors to stderr.

static void error_callback(void *data, const char *msg, int errnum) {
  struct print_data *pdata = (struct print_data *)data;

  if (pdata->state->filename != NULL) {
    fprintf(stderr, "%s: ", pdata->state->filename);
  }
  fprintf(stderr, "libstacktrail: %s", msg);
  if (errnum > 0) {
    fprintf(stderr, ": %s", strerror(errnum));
  }
  fputc('\n', stderr);
}

// Print the module at the end of a line, if there is one.

static void print_module_callback(void *data, uintptr_t addr ATTRIBUTE_UNUSED,
                                  const char *filename,
                                  uintptr_t file_address) {
  const struct print_data *pdata = (const struct print_data *)data;

  if (filename != NULL) {
    fprintf(pdata->f, " (%s+0x%" PRIxPTR ")", filename, file_address);
  }
}

// Print one level of a backtrace if we couldn't get a file or function name.
// Use syminfo to try to get a symbol name.

static void print_symbol(struct print_data *pdata, uintptr_t pc,
                         const char *symname, uintptr_t symval) {
  if (symname == NULL) {
    fprintf(pdata->f, "    #%d 0x%" PRIxPTR " in ???", pdata->index, pc);
  } else {
    fprintf(pdata->f, "    #%d 0x%" PRIxPTR " in %s+0x%" PRIxPTR, pdata->index,
            pc, readable_name(pdata, symname), pc - symval);
  }
  stacktrail_find_module(pdata->state, pc, print_module_callback, pdata);
  fputc('\n', pdata->f);
  ++pdata->index;
}

static void print_syminfo_callback(void *data, uintptr_t pc,
                                   const char *symname, uintptr_t symval,
                                   uintptr_t symsize ATTRIBUTE_UNUSED) {
  print_symbol((struct print_data *)stacktrail_own_data(data), pc, symname,
               symval);
}

// The same for a frame with a file name but no line.  If the symbol table does
// not know the function, or another one, as for an inlined one, print nothing.

static void print_function_callback(void *data, uintptr_t pc,
                                    const char *symname, uintptr_t symval,
                                    uintptr_t symsize ATTRIBUTE_UNUSED) {
  struct print_data *pdata = (struct print_data *)stacktrail_own_data(data);

  if (symname != NULL &&
      (pdata->function == NULL || strcmp(symname, pdata->function) == 0)) {
    print_symbol(pdata, pc, symname, symval);
    pdata->is_printed = 1;
  }
}

// Print one level of a backtrace.

static int print_frame(struct print_data *pdata, uintptr_t pc,
                       const char *filename, int lineno, const char *function) {
  // The last frame can be the end marker of the stack, which is no function.
  if (pc == UINTPTR_MAX) {
    return 0;
  }

  // Without a file name, any function name comes from the symbol table.
  // Look it up there to print the offset too.
  if (filename == NULL) {
    stacktrail_syminfo(pdata->state, pc, print_syminfo_callback, error_callback,
                       pdata);
    return 0;
  }

  // Without a line, the offset in the function says more than the file.
  if (lineno == 0) {
    pdata->function = function;
    pdata->is_printed = 0;
    (void)stacktrail_syminfo(pdata->state, pc, print_function_callback,
                             stacktrail_ignore_error, pdata);
    if (pdata->is_printed) {
      return 0;
    }
  }

  fprintf(pdata->f, "    #%d 0x%" PRIxPTR " in %s %s:%d\n", pdata->index, pc,
          function == NULL ? "???" : readable_name(pdata, function), filename,
          lineno);
  ++pdata->index;
  return 0;
}

static int print_callback(void *data, uintptr_t pc, const char *filename,
                          int lineno, const char *function) {
  return print_frame((struct print_data *)stacktrail_own_data(data), pc,
                     filename, lineno, function);
}

// Print a backtrace.

void __attribute__((noinline)) stacktrail_print(struct stacktrail_state *state,
                                                int skip, FILE *f) {
  struct print_data data;

  init_print_data(&data, state, f, NULL, NULL);
  // Skip the frame of this function too.  So each of the two functions calls
  // stacktrail_full itself: a function between them would be another frame.
  stacktrail_full(state, skip < INT_MAX ? skip + 1 : skip, print_callback,
                  error_callback, (void *)&data);
}

// The same with names that DEMANGLE makes readable.

void __attribute__((noinline)) stacktrail_print_demangled(
    struct stacktrail_state *state, int skip, FILE *f,
    stacktrail_demangle_callback demangle, void *demangle_data) {
  struct print_data data;

  init_print_data(&data, state, f, demangle, demangle_data);
  stacktrail_full(state, skip < INT_MAX ? skip + 1 : skip, print_callback,
                  error_callback, (void *)&data);
}
