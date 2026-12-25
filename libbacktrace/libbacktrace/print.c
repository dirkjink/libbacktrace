// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Print the current backtrace.

#include <libbacktrace/backtrace.h>
#include <libbacktrace/private/config.h>
#include <libbacktrace/private/internal.h>

#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>

// Passed to callbacks.

struct print_data {
  struct backtrace_state *state;
  FILE *f;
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

static void print_symbol(const struct print_data *pdata, uintptr_t pc,
                         const char *symname, uintptr_t symval) {
  if (symname == NULL) {
    fprintf(pdata->f, "0x%lx ???\n\t???:0\n", (unsigned long)pc);
  } else {
    fprintf(pdata->f, "0x%lx ???\n\t%s+0x%lx:0\n", (unsigned long)pc, symname,
            (unsigned long)(pc - symval));
  }
}

static void print_syminfo_callback(void *data, uintptr_t pc,
                                   const char *symname, uintptr_t symval,
                                   uintptr_t symsize ATTRIBUTE_UNUSED) {
  print_symbol((const struct print_data *)data, pc, symname, symval);
}

// The same for a state with the flag MOREDATA, whose callbacks get a struct
// backtrace_moredata.

static void print_syminfo_callback_moredata(
    void *data, uintptr_t pc, const char *symname, uintptr_t symval,
    uintptr_t symsize ATTRIBUTE_UNUSED) {
  const struct backtrace_moredata *md = (const struct backtrace_moredata *)data;

  print_symbol((const struct print_data *)md->backtrace_data, pc, symname,
               symval);
}

// Print one level of a backtrace.

static int print_frame(struct print_data *pdata, uintptr_t pc,
                       const char *filename, int lineno, const char *function) {
  // Without a file name, any function name comes from the symbol table.
  // Look it up there to print the offset too.
  if (filename == NULL) {
    backtrace_syminfo(pdata->state, pc,
                      (pdata->state->moredata ? print_syminfo_callback_moredata
                                              : print_syminfo_callback),
                      error_callback, pdata);
    return 0;
  }

  fprintf(pdata->f, "0x%lx %s\n\t%s:%d\n", (unsigned long)pc,
          function == NULL ? "???" : function,
          filename == NULL ? "???" : filename, lineno);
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
  // Skip the frame of this function too.
  backtrace_full(state, skip < INT_MAX ? skip + 1 : skip,
                 (state->moredata ? print_callback_moredata : print_callback),
                 error_callback, (void *)&data);
}
