// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Print the current backtrace, one line per frame, like the sanitizers of GCC
// and Clang:
//
//     #0 0x401234 in function file.c:12
//     #1 0x401300 in symbol+0x1c
//     #2 0x401400 in ???

#include <libbacktrace/backtrace.h>
#include <libbacktrace/private/config.h>
#include <libbacktrace/private/internal.h>

#include <inttypes.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>

// Passed to callbacks.

struct print_data {
  struct backtrace_state *state;
  FILE *f;
  // The number of the next frame.
  int index;
};

// Print errors to stderr.

static void error_callback(void *data, const char *msg, int errnum) {
  struct print_data *pdata = (struct print_data *)data;

  if (pdata->state->filename != NULL) {
    fprintf(stderr, "%s: ", pdata->state->filename);
  }
  fprintf(stderr, "libbacktrace: %s", msg);
  if (errnum > 0) {
    fprintf(stderr, ": %s", strerror(errnum));
  }
  fputc('\n', stderr);
}

// Print one level of a backtrace if we couldn't get a file or function name.
// Use syminfo to try to get a symbol name.

static void print_symbol(struct print_data *pdata, uintptr_t pc,
                         const char *symname, uintptr_t symval) {
  if (symname == NULL) {
    fprintf(pdata->f, "    #%d 0x%" PRIxPTR " in ???\n", pdata->index, pc);
  } else {
    fprintf(pdata->f, "    #%d 0x%" PRIxPTR " in %s+0x%" PRIxPTR "\n",
            pdata->index, pc, symname, pc - symval);
  }
  ++pdata->index;
}

static void print_syminfo_callback(void *data, uintptr_t pc,
                                   const char *symname, uintptr_t symval,
                                   uintptr_t symsize ATTRIBUTE_UNUSED) {
  print_symbol((struct print_data *)data, pc, symname, symval);
}

// The same for a state with the flag MOREDATA, whose callbacks get a struct
// backtrace_moredata.

static void print_syminfo_callback_moredata(
    void *data, uintptr_t pc, const char *symname, uintptr_t symval,
    uintptr_t symsize ATTRIBUTE_UNUSED) {
  const struct backtrace_moredata *md = (const struct backtrace_moredata *)data;

  print_symbol((struct print_data *)md->backtrace_data, pc, symname, symval);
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
    backtrace_syminfo(pdata->state, pc,
                      (pdata->state->moredata ? print_syminfo_callback_moredata
                                              : print_syminfo_callback),
                      error_callback, pdata);
    return 0;
  }

  fprintf(pdata->f, "    #%d 0x%" PRIxPTR " in %s %s:%d\n", pdata->index, pc,
          function == NULL ? "???" : function, filename, lineno);
  ++pdata->index;
  return 0;
}

static int print_callback(void *data, uintptr_t pc, const char *filename,
                          int lineno, const char *function) {
  return print_frame((struct print_data *)data, pc, filename, lineno, function);
}

static int print_callback_moredata(void *data, uintptr_t pc,
                                   const char *filename, int lineno,
                                   const char *function) {
  const struct backtrace_moredata *md = (const struct backtrace_moredata *)data;

  return print_frame((struct print_data *)md->backtrace_data, pc, filename,
                     lineno, function);
}

// Print a backtrace.

void __attribute__((noinline)) backtrace_print(struct backtrace_state *state,
                                               int skip, FILE *f) {
  struct print_data data;

  data.state = state;
  data.f = f;
  data.index = 0;
  // Skip the frame of this function too.
  backtrace_full(state, skip < INT_MAX ? skip + 1 : skip,
                 (state->moredata ? print_callback_moredata : print_callback),
                 error_callback, (void *)&data);
}
