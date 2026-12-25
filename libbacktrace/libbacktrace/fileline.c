// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Get file and line number information in a backtrace.

#include <libbacktrace/backtrace.h>
#include <libbacktrace/private/config.h>
#include <libbacktrace/private/internal.h>
#include <libbacktrace/private/platform_config.h>

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#if defined(HAVE_KERN_PROC_ARGS) || defined(HAVE_KERN_PROC)
#  include <sys/sysctl.h>
#endif

#ifdef HAVE_MACH_O_DYLD_H
#  include <mach-o/dyld.h>
#endif

#if LIBBACKTRACE_IS(OS_HPUX)
#  include <dl.h>
#endif

#ifdef HAVE_WINDOWS_H
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif

#  ifndef NOMINMAX
#    define NOMINMAX
#  endif

#  include <windows.h>
#endif

#ifndef HAVE_GETEXECNAME
#  define getexecname() NULL
#endif

#if LIBBACKTRACE_IS(OS_HPUX)
static char *hpux_get_executable_path(struct backtrace_state *state,
                                      backtrace_error_callback error_callback,
                                      void *data) {
  struct shl_descriptor *desc;
  size_t len = sizeof(struct shl_descriptor);

  desc = backtrace_alloc(state, len, error_callback, data);
  if (desc == NULL) {
    return NULL;
  }

  if (shl_get_r(0, desc) == -1) {
    backtrace_free(state, desc, len, error_callback, data);
    return NULL;
  }

  return desc->filename;
}

#else

#  define hpux_get_executable_path(state, error_callback, data) NULL

#endif

#if !defined(HAVE_KERN_PROC_ARGS) && !defined(HAVE_KERN_PROC)

#  define sysctl_exec_name1(state, error_callback, data) NULL
#  define sysctl_exec_name2(state, error_callback, data) NULL

#else  // defined (HAVE_KERN_PROC_ARGS) || defined (HAVE_KERN_PROC)

static char *sysctl_exec_name(struct backtrace_state *state, int mib0, int mib1,
                              int mib2, int mib3,
                              backtrace_error_callback error_callback,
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
  name = (char *)backtrace_alloc(state, len, error_callback, data);
  if (name == NULL) {
    return NULL;
  }
  rlen = len;
  if (sysctl(mib, 4, name, &rlen, NULL, 0) < 0) {
    backtrace_free(state, name, len, error_callback, data);
    return NULL;
  }
  return name;
}

#  ifdef HAVE_KERN_PROC_ARGS

static char *sysctl_exec_name1(struct backtrace_state *state,
                               backtrace_error_callback error_callback,
                               void *data) {
  // This variant is used on NetBSD.
  return sysctl_exec_name(state, CTL_KERN, KERN_PROC_ARGS, -1,
                          KERN_PROC_PATHNAME, error_callback, data);
}

#  else

#    define sysctl_exec_name1(state, error_callback, data) NULL

#  endif

#  ifdef HAVE_KERN_PROC

static char *sysctl_exec_name2(struct backtrace_state *state,
                               backtrace_error_callback error_callback,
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

static char *macho_get_executable_path(struct backtrace_state *state,
                                       backtrace_error_callback error_callback,
                                       void *data) {
  uint32_t len;
  char *name;

  len = 0;
  if (_NSGetExecutablePath(NULL, &len) == 0) {
    return NULL;
  }
  name = (char *)backtrace_alloc(state, len, error_callback, data);
  if (name == NULL) {
    return NULL;
  }
  if (_NSGetExecutablePath(name, &len) != 0) {
    backtrace_free(state, name, len, error_callback, data);
    return NULL;
  }
  return name;
}

#else  // !defined (HAVE_MACH_O_DYLD_H)

#  define macho_get_executable_path(state, error_callback, data) NULL

#endif  // !defined (HAVE_MACH_O_DYLD_H)

#if HAVE_DECL__PGMPTR

#  define windows_executable_filename() _pgmptr

#else  // !HAVE_DECL__PGMPTR

#  define windows_executable_filename() NULL

#endif  // !HAVE_DECL__PGMPTR

#ifdef HAVE_WINDOWS_H

#  define FILENAME_BUF_SIZE (MAX_PATH)

static char *windows_get_executable_path(
    char *buf, backtrace_error_callback error_callback, void *data) {
  size_t got;
  DWORD error;

  got = GetModuleFileNameA(NULL, buf, FILENAME_BUF_SIZE - 1);
  error = GetLastError();
  if (got == 0 ||
      (got == FILENAME_BUF_SIZE - 1 && error == ERROR_INSUFFICIENT_BUFFER)) {
    char message[100];

    // The code is not an errno value, so it cannot be the last argument.
    snprintf(message, sizeof message,
             "could not get the filename of the current executable: "
             "Windows error %lu",
             error);
    error_callback(data, message, 0);
    return NULL;
  }
  return buf;
}

#else  // !defined (HAVE_WINDOWS_H)

#  define windows_get_executable_path(buf, error_callback, data) NULL
#  define FILENAME_BUF_SIZE 64

#endif  // !defined (HAVE_WINDOWS_H)

fileline backtrace_publish(struct backtrace_state *state, int found_sym,
                           syminfo syms, syminfo nosyms, fileline own,
                           fileline nodebug) {
  fileline present;

  if (!state->threaded) {
    if (found_sym) {
      state->syminfo_fn = syms;
    } else if (state->syminfo_fn == NULL) {
      state->syminfo_fn = nosyms;
    }
    present = state->fileline_fn;
  } else {
    if (found_sym) {
      backtrace_atomic_store_pointer(&state->syminfo_fn, syms);
    } else {
      (void)__sync_bool_compare_and_swap(&state->syminfo_fn, NULL, nosyms);
    }
    present = backtrace_atomic_load_pointer(&state->fileline_fn);
  }

  return present == NULL || present == nodebug ? own : present;
}

// Initialize the fileline information from the executable.  Returns 1
// on success, 0 on failure.

static int fileline_initialize(struct backtrace_state *state,
                               backtrace_error_callback error_callback,
                               void *data) {
  int failed;
  fileline fileline_fn;
  int pass;
  int called_error_callback;
  int descriptor;
  const char *filename;
  char buf[FILENAME_BUF_SIZE];

  // Look at the function first.  If several threads initialize the state at
  // once and one of them fails, the result of the others still counts.
  if (!state->threaded) {
    fileline_fn = state->fileline_fn;
  } else {
    fileline_fn = backtrace_atomic_load_pointer(&state->fileline_fn);
  }
  if (fileline_fn != NULL) {
    return 1;
  }

  if (!state->threaded) {
    failed = state->fileline_initialization_failed;
  } else {
    failed = backtrace_atomic_load_int(&state->fileline_initialization_failed);
  }

  if (failed) {
    error_callback(data, "failed to read executable information", -1);
    return 0;
  }

  // We have not initialized the information.  Do it now.

  descriptor = -1;
  called_error_callback = 0;
  // The other names are those of the running program.
  for (pass = 0; pass < (state->file_only ? 1 : 11); ++pass) {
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
        // to the wine binary (and thus doesn't work).
        filename = windows_executable_filename();
        break;
      case 3:
        filename = "/proc/self/exe";
        break;
      case 4:
        filename = "/proc/curproc/file";
        break;
      case 5:
        snprintf(buf, sizeof(buf), "/proc/%ld/object/a.out", (long)getpid());
        filename = buf;
        break;
      case 6:
        filename = sysctl_exec_name1(state, error_callback, data);
        break;
      case 7:
        filename = sysctl_exec_name2(state, error_callback, data);
        break;
      case 8:
        filename = macho_get_executable_path(state, error_callback, data);
        break;
      case 9:
        filename = windows_get_executable_path(buf, error_callback, data);
        break;
      case 10:
        filename = hpux_get_executable_path(state, error_callback, data);
        break;
      default:
        abort();
    }

    if (filename == NULL) {
      continue;
    }

    descriptor =
        backtrace_open(filename, error_callback, data, &does_not_exist);
    if (descriptor < 0 && !does_not_exist) {
      called_error_callback = 1;
      break;
    }
    if (descriptor >= 0) {
      break;
    }
  }

  if (descriptor < 0) {
    if (!called_error_callback) {
      if (state->filename != NULL) {
        error_callback(data, state->filename, ENOENT);
      } else {
        error_callback(data, "libbacktrace could not find executable to open",
                       0);
      }
    }
    failed = 1;
  }

  if (!failed) {
    if (!backtrace_initialize(state, filename, descriptor, error_callback, data,
                              &fileline_fn)) {
      failed = 1;
    }
  }

  if (failed) {
    if (!state->threaded) {
      state->fileline_initialization_failed = 1;
    } else {
      backtrace_atomic_store_int(&state->fileline_initialization_failed, 1);
    }
    return 0;
  }

  if (!state->threaded) {
    state->fileline_fn = fileline_fn;
  } else {
    backtrace_atomic_store_pointer(&state->fileline_fn, fileline_fn);

    // Note that if two threads initialize at once, one of the data
    // sets may be leaked.
  }

  return 1;
}

// Given a PC, find the file name, line number, and function name.

int backtrace_pcinfo(struct backtrace_state *state, uintptr_t pc,
                     backtrace_full_callback callback,
                     backtrace_error_callback error_callback, void *data) {
  fileline fileline_fn;

  if (error_callback == NULL) {
    error_callback = backtrace_ignore_error;
  }

  if (!fileline_initialize(state, error_callback, data)) {
    return 0;
  }

  if (!state->threaded) {
    fileline_fn = state->fileline_fn;
  } else {
    fileline_fn = backtrace_atomic_load_pointer(&state->fileline_fn);
  }

  return fileline_fn(state, pc, callback, error_callback, data);
}

// Given a PC, find the symbol for it, and its value.

int backtrace_syminfo(struct backtrace_state *state, uintptr_t addr,
                      backtrace_syminfo_callback callback,
                      backtrace_error_callback error_callback, void *data) {
  syminfo syminfo_fn;

  if (error_callback == NULL) {
    error_callback = backtrace_ignore_error;
  }

  if (!fileline_initialize(state, error_callback, data)) {
    return 0;
  }

  if (!state->threaded) {
    syminfo_fn = state->syminfo_fn;
  } else {
    syminfo_fn = backtrace_atomic_load_pointer(&state->syminfo_fn);
  }

  syminfo_fn(state, addr, callback, error_callback, data);
  return 1;
}

// What backtrace_symbol_fileline passes through the symbol lookup.

struct symbol_fileline_data {
  backtrace_full_callback callback;
  backtrace_error_callback error_callback;
  void *data;
  int ret;
};

// Report a symbol as a frame without a file and a line.

static void symbol_fileline_callback(void *data, uintptr_t pc,
                                     const char *symname,
                                     uintptr_t symval ATTRIBUTE_UNUSED,
                                     uintptr_t symsize ATTRIBUTE_UNUSED) {
  struct symbol_fileline_data *sdata = (struct symbol_fileline_data *)data;

  sdata->ret = sdata->callback(sdata->data, pc, NULL, 0, symname);
}

// The same for a state that passes a struct backtrace_moredata.

static void symbol_fileline_callback_moredata(
    void *data, uintptr_t pc, const char *symname,
    uintptr_t symval ATTRIBUTE_UNUSED, uintptr_t symsize ATTRIBUTE_UNUSED) {
  struct backtrace_moredata *md = (struct backtrace_moredata *)data;
  struct symbol_fileline_data *sdata;
  struct backtrace_moredata callback_md;

  sdata = (struct symbol_fileline_data *)md->backtrace_data;
  memset(&callback_md, 0, sizeof callback_md);
  callback_md.backtrace_version = BACKTRACE_MOREDATA_VERSION;
  callback_md.backtrace_data = sdata->data;
  sdata->ret = sdata->callback(&callback_md, pc, NULL, 0, symname);
}

static void symbol_fileline_error(void *data, const char *msg, int errnum) {
  struct symbol_fileline_data *sdata = (struct symbol_fileline_data *)data;

  sdata->error_callback(sdata->data, msg, errnum);
}

// Return the name in the symbol table for PC.

int backtrace_symbol_fileline(struct backtrace_state *state, uintptr_t pc,
                              syminfo nosyms, const char *message,
                              backtrace_full_callback callback,
                              backtrace_error_callback error_callback,
                              void *data) {
  struct symbol_fileline_data sdata;
  void *fileline_data;
  syminfo syminfo_fn;

  if (!state->threaded) {
    fileline_data = state->fileline_data;
    syminfo_fn = state->syminfo_fn;
  } else {
    fileline_data = backtrace_atomic_load_pointer(&state->fileline_data);
    syminfo_fn = backtrace_atomic_load_pointer(&state->syminfo_fn);
  }

  // If two threads initialize at once, the one that found no debug info may
  // have been the last to store its function.
  if (fileline_data != NULL) {
    return backtrace_dwarf_fileline(state, pc, callback, error_callback, data);
  }

  if (syminfo_fn == NULL || syminfo_fn == nosyms) {
    error_callback(data, message, -1);
    return 0;
  }

  sdata.callback = callback;
  sdata.error_callback = error_callback;
  sdata.data = data;
  sdata.ret = 0;
  syminfo_fn(state, pc,
             state->moredata ? symbol_fileline_callback_moredata
                             : symbol_fileline_callback,
             symbol_fileline_error, &sdata);
  return sdata.ret;
}
