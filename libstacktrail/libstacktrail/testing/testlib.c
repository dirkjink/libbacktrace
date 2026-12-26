// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Test functions for libstacktrail library.

#include <libstacktrail/testing/testlib.h>

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/filenames.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The backtrace state.

void *state;

// The number of failures.

int failures;

// Return the base name in a path.

const char *base(const char *p) {
  const char *last;
  const char *s;

  last = NULL;
  for (s = p; *s != '\0'; ++s) {
    if (IS_DIR_SEPARATOR(*s)) {
      last = s + 1;
    }
  }
  return last != NULL ? last : p;
}

// Check an entry in a struct info array.

void check(const char *name, int index, const struct info *all, int want_lineno,
           const char *want_function, const char *want_file, int *failed) {
  if (*failed) {
    return;
  }
  if (all[index].filename == NULL || all[index].function == NULL) {
    fprintf(stderr, "%s: [%d]: missing file name or function name\n", name,
            index);
    *failed = 1;
    return;
  }
  if (strcmp(base(all[index].filename), want_file) != 0) {
    fprintf(stderr, "%s: [%d]: got %s expected %s\n", name, index,
            all[index].filename, want_file);
    *failed = 1;
  }
  if (all[index].lineno != want_lineno) {
    fprintf(stderr, "%s: [%d]: got %d expected %d\n", name, index,
            all[index].lineno, want_lineno);
    *failed = 1;
  }
  if (strcmp(all[index].function, want_function) != 0) {
    fprintf(stderr, "%s: [%d]: got %s expected %s\n", name, index,
            all[index].function, want_function);
    *failed = 1;
  }
}

// The backtrace callback function.

int callback_one(void *vdata, uintptr_t pc ATTRIBUTE_UNUSED,
                 const char *filename, int lineno, const char *function) {
  struct bdata *data = (struct bdata *)vdata;
  struct info *p;

  if (data->index >= data->max) {
    fprintf(stderr, "callback_one: callback called too many times\n");
    data->failed = 1;
    return 1;
  }

  p = &data->all[data->index];
  if (filename == NULL) {
    p->filename = NULL;
  } else {
    p->filename = strdup(filename);
    assert(p->filename != NULL);
  }
  p->lineno = lineno;
  if (function == NULL) {
    p->function = NULL;
  } else {
    p->function = strdup(function);
    assert(p->function != NULL);
  }
  ++data->index;

  return 0;
}

// An error callback passed to backtrace.

void error_callback_one(void *vdata, const char *msg, int errnum) {
  struct bdata *data = (struct bdata *)vdata;

  fprintf(stderr, "%s", msg);
  if (errnum > 0) {
    fprintf(stderr, ": %s", strerror(errnum));
  }
  fprintf(stderr, "\n");
  data->failed = 1;
}

// The stacktrail_simple callback function.

int callback_two(void *vdata, uintptr_t pc) {
  struct sdata *data = (struct sdata *)vdata;

  if (data->index >= data->max) {
    fprintf(stderr, "callback_two: callback called too many times\n");
    data->failed = 1;
    return 1;
  }

  data->addrs[data->index] = pc;
  ++data->index;

  return 0;
}

// An error callback passed to stacktrail_simple.

void error_callback_two(void *vdata, const char *msg, int errnum) {
  struct sdata *data = (struct sdata *)vdata;

  fprintf(stderr, "%s", msg);
  if (errnum > 0) {
    fprintf(stderr, ": %s", strerror(errnum));
  }
  fprintf(stderr, "\n");
  data->failed = 1;
}

// The stacktrail_syminfo callback function.

void callback_three(void *vdata, uintptr_t pc ATTRIBUTE_UNUSED,
                    const char *symname, uintptr_t symval, uintptr_t symsize) {
  struct symdata *data = (struct symdata *)vdata;

  if (symname == NULL) {
    data->name = NULL;
  } else {
    data->name = strdup(symname);
    assert(data->name != NULL);
  }
  data->val = symval;
  data->size = symsize;
}

// The stacktrail_syminfo error callback function.

void error_callback_three(void *vdata, const char *msg, int errnum) {
  struct symdata *data = (struct symdata *)vdata;

  fprintf(stderr, "%s", msg);
  if (errnum > 0) {
    fprintf(stderr, ": %s", strerror(errnum));
  }
  fprintf(stderr, "\n");
  data->failed = 1;
}

// The stacktrail_create_state error callback function.

void error_callback_create(void *data ATTRIBUTE_UNUSED, const char *msg,
                           int errnum) {
  fprintf(stderr, "%s", msg);
  if (errnum > 0) {
    fprintf(stderr, ": %s", strerror(errnum));
  }
  fprintf(stderr, "\n");
  exit(EXIT_FAILURE);
}

// The backtrace callback function for a state with additional info.

int md_callback_one(void *vdata, uintptr_t pc, const char *filename, int lineno,
                    const char *function) {
  struct stacktrail_moredata *md = (struct stacktrail_moredata *)vdata;
  struct mddata *mddata = (struct mddata *)md->stacktrail_data;
  struct bdata *data = &mddata->bdata;

  if (md->stacktrail_version != STACKTRAIL_MOREDATA_VERSION) {
    fprintf(stderr,
            "md_callback_one: wrong moredata version: got %u, want %u\n",
            md->stacktrail_version, STACKTRAIL_MOREDATA_VERSION);
    data->failed = 1;
    return 1;
  }

  if (data->index < data->max) {
    mddata->mdall[data->index].decl_lineno = md->stacktrail_decl_lineno;
  }

  return callback_one((void *)data, pc, filename, lineno, function);
}

// An error callback that does nothing.

void ignore_error(void *data ATTRIBUTE_UNUSED, const char *msg ATTRIBUTE_UNUSED,
                  int errnum ATTRIBUTE_UNUSED) {}

// Print and count the result of a test.

void check_that(const char *test, int passed) {
  printf("%s: %s\n", passed ? "PASS" : "FAIL", test);
  if (!passed) {
    ++failures;
  }
}

// Look up a variable by an address inside it.

void check_variable(const char *name, const void *variable, size_t size,
                    stacktrail_syminfo_callback callback) {
  static const char test[] = "stacktrail_syminfo variable";
  const uintptr_t start = (uintptr_t)variable;
  const size_t length = strlen(name);
  struct symdata symdata = {NULL, 0, 0, 0};
  int i;

  i = stacktrail_syminfo(state, size > 1 ? start + 1 : start, callback,
                         error_callback_three, &symdata);
  if (i == 0) {
    fprintf(stderr, "%s: unexpected return value %d\n", test, i);
    symdata.failed = 1;
  }

  if (!symdata.failed) {
    if (symdata.name == NULL) {
      fprintf(stderr, "%s: NULL name\n", test);
      symdata.failed = 1;
    } else if (!(strncmp(symdata.name, name, length) == 0 &&
                 (symdata.name[length] == '\0' ||
                  symdata.name[length] == '.'))) {
      fprintf(stderr, "%s: unexpected name got %s expected %s\n", test,
              symdata.name, name);
      symdata.failed = 1;
    } else if (symdata.val != start) {
      fprintf(stderr, "%s: unexpected value got %lx expected %lx\n", test,
              (unsigned long)symdata.val, (unsigned long)start);
      symdata.failed = 1;
    } else if (symdata.size != size && symdata.size != 0) {
      fprintf(stderr, "%s: unexpected size got %lx expected %lx\n", test,
              (unsigned long)symdata.size, (unsigned long)size);
      symdata.failed = 1;
    }
  }

  check_that(test, !symdata.failed);
}
