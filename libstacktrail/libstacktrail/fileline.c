// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Get file and line number information in a backtrace.

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

#if defined(HAVE_KERN_PROC_ARGS) || defined(HAVE_KERN_PROC)
#  include <sys/sysctl.h>
#endif

#ifdef HAVE_MACH_O_DYLD_H
#  include <mach-o/dyld.h>
#endif

#ifndef HAVE_GETEXECNAME
#  define getexecname() NULL
#endif

#if !defined(HAVE_KERN_PROC_ARGS) && !defined(HAVE_KERN_PROC)

#  define sysctl_exec_name1(state, error_callback, data) NULL
#  define sysctl_exec_name2(state, error_callback, data) NULL

#else  // defined (HAVE_KERN_PROC_ARGS) || defined (HAVE_KERN_PROC)

static char *sysctl_exec_name(struct stacktrail_state *state, int mib0,
                              int mib1, int mib2, int mib3,
                              stacktrail_error_callback error_callback,
                              void *data) {
  int mib[4];
  size_t len;
  char *name;
  size_t rlen;

  mib[0] = mib0;
  mib[1] = mib1;
  mib[2] = mib2;
  mib[3] = mib3;

  if (sysctl(mib, 4, NULL, &len, NULL, 0) < 0) {
    return NULL;
  }
  name = (char *)stacktrail_alloc(state, len, error_callback, data);
  if (name == NULL) {
    return NULL;
  }
  rlen = len;
  if (sysctl(mib, 4, name, &rlen, NULL, 0) < 0) {
    stacktrail_free(state, name, len, error_callback, data);
    return NULL;
  }
  return name;
}

#  ifdef HAVE_KERN_PROC_ARGS

static char *sysctl_exec_name1(struct stacktrail_state *state,
                               stacktrail_error_callback error_callback,
                               void *data) {
  // This variant is used on NetBSD.
  return sysctl_exec_name(state, CTL_KERN, KERN_PROC_ARGS, -1,
                          KERN_PROC_PATHNAME, error_callback, data);
}

#  else

#    define sysctl_exec_name1(state, error_callback, data) NULL

#  endif

#  ifdef HAVE_KERN_PROC

static char *sysctl_exec_name2(struct stacktrail_state *state,
                               stacktrail_error_callback error_callback,
                               void *data) {
  // This variant is used on FreeBSD.
  return sysctl_exec_name(state, CTL_KERN, KERN_PROC, KERN_PROC_PATHNAME, -1,
                          error_callback, data);
}

#  else

#    define sysctl_exec_name2(state, error_callback, data) NULL

#  endif

#endif  // defined (HAVE_KERN_PROC_ARGS) || defined (HAVE_KERN_PROC)

#ifdef HAVE_MACH_O_DYLD_H

static char *macho_get_executable_path(struct stacktrail_state *state,
                                       stacktrail_error_callback error_callback,
                                       void *data) {
  uint32_t len;
  char *name;

  len = 0;
  if (_NSGetExecutablePath(NULL, &len) == 0) {
    return NULL;
  }
  name = (char *)stacktrail_alloc(state, len, error_callback, data);
  if (name == NULL) {
    return NULL;
  }
  if (_NSGetExecutablePath(name, &len) != 0) {
    stacktrail_free(state, name, len, error_callback, data);
    return NULL;
  }
  return name;
}

#else  // !defined (HAVE_MACH_O_DYLD_H)

#  define macho_get_executable_path(state, error_callback, data) NULL

#endif  // !defined (HAVE_MACH_O_DYLD_H)

#if HAVE_DECL_PGMPTR

#  define windows_executable_filename() _pgmptr

#else  // !HAVE_DECL_PGMPTR

#  define windows_executable_filename() NULL

#endif  // !HAVE_DECL_PGMPTR

fileline stacktrail_publish(struct stacktrail_state *state, int found_sym,
                            syminfo syms, syminfo nosyms, fileline own,
                            fileline nodebug) {
  fileline present;

  if (found_sym) {
    stacktrail_store_syminfo_fn(state, syms);
  } else if (!state->threaded) {
    if (state->syminfo_fn == NULL) {
      state->syminfo_fn = nosyms;
    }
  } else {
    (void)stacktrail_sync_bool_compare_and_swap(&state->syminfo_fn, NULL,
                                                nosyms);
  }
  present = stacktrail_load_fileline_fn(state);

  return present == NULL || present == nodebug ? own : present;
}

// Return whether STATE could not be initialized before.

static int has_failed(struct stacktrail_state *state) {
  if (!state->threaded) {
    return state->fileline_initialization_failed;
  }
  return stacktrail_atomic_load_int(&state->fileline_initialization_failed);
}

static void set_failed(struct stacktrail_state *state) {
  if (!state->threaded) {
    state->fileline_initialization_failed = 1;
  } else {
    stacktrail_atomic_store_int(&state->fileline_initialization_failed, 1);
  }
}

static void store_fileline_fn(struct stacktrail_state *state,
                              fileline fileline_fn) {
  if (!state->threaded) {
    state->fileline_fn = fileline_fn;
  } else {
    stacktrail_atomic_store_pointer(&state->fileline_fn, fileline_fn);
  }
}

// Initialize the fileline information from the executable.  Returns 1
// on success, 0 on failure.

static int fileline_initialize(struct stacktrail_state *state,
                               stacktrail_error_callback error_callback,
                               void *data) {
  int failed;
  fileline fileline_fn;
  int pass;
  int called_error_callback;
  int given_errno;
  int descriptor;
  const char *filename;
  char buf[64];

  // Look at the function first.  If several threads initialize the state at
  // once and one of them fails, the result of the others still counts.
  fileline_fn = stacktrail_load_fileline_fn(state);
  if (fileline_fn != NULL) {
    return 1;
  }

  if (has_failed(state)) {
    error_callback(data, "failed to read executable information", -1);
    return 0;
  }

  // We have not initialized the information.  Do it now.

  failed = 0;
  descriptor = -1;
  called_error_callback = 0;
  given_errno = ENOENT;
  // The other names are those of the running program.
  for (pass = 0; pass < (state->file_only ? 1 : 10); ++pass) {
    int does_not_exist;

    switch (pass) {
      case 0:
        filename = state->filename;
        break;
      case 1:
        filename = getexecname();
        break;
      case 2:
        // Test this before /proc/self/exe, as the latter exists but points
        // to the wine binary (and thus doesn't work).  The name may not exist
        // in the code page, so the file is opened without it.  The empty name
        // means the program.
        filename = NULL;
#ifdef HAVE_WINDOWS_H
        descriptor = stacktrail_open_module(state, NULL, error_callback, data,
                                            &does_not_exist);
        if (descriptor >= 0) {
          filename = "";
        } else if (!does_not_exist) {
          called_error_callback = 1;
        }
#endif
        break;
      case 3:
        // The same without windows.h.
        filename = windows_executable_filename();
        break;
      case 4:
        filename = "/proc/self/exe";
        break;
      case 5:
        filename = "/proc/curproc/file";
        break;
      case 6:
        snprintf(buf, sizeof(buf), "/proc/%ld/object/a.out", (long)getpid());
        filename = buf;
        break;
      case 7:
        filename = sysctl_exec_name1(state, error_callback, data);
        break;
      case 8:
        filename = sysctl_exec_name2(state, error_callback, data);
        break;
      case 9:
        filename = macho_get_executable_path(state, error_callback, data);
        break;
      default:
        abort();
    }

    if (descriptor >= 0 || called_error_callback) {
      break;
    }
    if (filename == NULL) {
      continue;
    }

    descriptor =
        stacktrail_open(filename, error_callback, data, &does_not_exist);
    if (descriptor < 0 && !does_not_exist) {
      called_error_callback = 1;
      break;
    }
    if (descriptor >= 0) {
      break;
    }
    if (filename == state->filename) {
      given_errno = does_not_exist;
    }
  }

  if (descriptor < 0) {
    if (!called_error_callback) {
      if (state->filename != NULL) {
        error_callback(data, state->filename, given_errno);
      } else {
        error_callback(data, "libstacktrail could not find executable to open",
                       0);
      }
    }
    failed = 1;
  }

  if (!failed) {
    if (!stacktrail_initialize(state, filename, descriptor, error_callback,
                               data, &fileline_fn)) {
      failed = 1;
    }
  }

  if (failed) {
    set_failed(state);
    return 0;
  }

  // Note that if two threads initialize at once, one of the data sets may be
  // leaked.
  store_fileline_fn(state, fileline_fn);

  return 1;
}

// Given a PC, find the file name, line number, and function name.

int stacktrail_pcinfo(struct stacktrail_state *state, uintptr_t pc,
                      stacktrail_full_callback callback,
                      stacktrail_error_callback error_callback, void *data) {
  if (error_callback == NULL) {
    error_callback = stacktrail_ignore_error;
  }

  if (!fileline_initialize(state, error_callback, data)) {
    return 0;
  }

  return stacktrail_load_fileline_fn(state)(state, pc, callback, error_callback,
                                            data);
}

// Given a PC, find the symbol for it, and its value.

int stacktrail_syminfo(struct stacktrail_state *state, uintptr_t addr,
                       stacktrail_syminfo_callback callback,
                       stacktrail_error_callback error_callback, void *data) {
  if (error_callback == NULL) {
    error_callback = stacktrail_ignore_error;
  }

  if (!fileline_initialize(state, error_callback, data)) {
    return 0;
  }

  return stacktrail_load_syminfo_fn(state)(state, addr, callback,
                                           error_callback, data);
}

// Given an address, find the module that it is in.

int stacktrail_module(struct stacktrail_state *state, uintptr_t addr,
                      stacktrail_module_callback callback,
                      stacktrail_error_callback error_callback, void *data) {
  if (error_callback == NULL) {
    error_callback = stacktrail_ignore_error;
  }

  if (state->file_only) {
    error_callback(data, "no modules with a state for a single file", 0);
    return 0;
  }

  if (!fileline_initialize(state, error_callback, data)) {
    return 0;
  }

  stacktrail_find_module(state, addr, callback, data);
  return 1;
}

// What stacktrail_symbol_fileline passes through the symbol lookup.

struct symbol_fileline_data {
  // See stacktrail_init_own_data.
  struct stacktrail_moredata own;
  const struct stacktrail_state *state;
  stacktrail_full_callback callback;
  stacktrail_error_callback error_callback;
  void *data;
  int ret;
};

// Report a symbol as a frame without a file and a line.

static void symbol_fileline_callback(void *data, uintptr_t pc,
                                     const char *symname,
                                     uintptr_t symval ATTRIBUTE_UNUSED,
                                     uintptr_t symsize ATTRIBUTE_UNUSED) {
  struct symbol_fileline_data *sdata =
      (struct symbol_fileline_data *)stacktrail_own_data(data);

  sdata->ret = stacktrail_report_frame(sdata->state, sdata->callback,
                                       sdata->data, pc, NULL, 0, symname, 0, 0);
}

static void symbol_fileline_error(void *data, const char *msg, int errnum) {
  struct symbol_fileline_data *sdata = (struct symbol_fileline_data *)data;

  sdata->error_callback(sdata->data, msg, errnum);
}

// Return the name in the symbol table for PC.

int stacktrail_symbol_fileline(struct stacktrail_state *state, uintptr_t pc,
                               syminfo nosyms, const char *message,
                               stacktrail_full_callback callback,
                               stacktrail_error_callback error_callback,
                               void *data) {
  struct symbol_fileline_data sdata;
  syminfo syminfo_fn;

  // If two threads initialize at once, the one that found no debug info may
  // have been the last to store its function.
  if (stacktrail_list_load(state, &state->fileline_data) != NULL) {
    return stacktrail_dwarf_fileline(state, pc, callback, error_callback, data);
  }

  syminfo_fn = stacktrail_load_syminfo_fn(state);
  if (syminfo_fn == NULL || syminfo_fn == nosyms) {
    error_callback(data, message, -1);
    return 0;
  }

  stacktrail_init_own_data(&sdata.own);
  sdata.state = state;
  sdata.callback = callback;
  sdata.error_callback = error_callback;
  sdata.data = data;
  sdata.ret = 0;
  (void)syminfo_fn(state, pc, symbol_fileline_callback, symbol_fileline_error,
                   &sdata);
  return sdata.ret;
}
