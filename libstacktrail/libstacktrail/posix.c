// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// POSIX file I/O routines for the backtrace library.

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/private/platform_config.h>
#include <libstacktrail/stacktrail.h>

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

#ifdef HAVE_WINDOWS_H
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif

#  ifndef NOMINMAX
#    define NOMINMAX
#  endif

#  include <windows.h>
#endif

#ifndef O_BINARY
#  define O_BINARY 0
#endif

#ifndef O_CLOEXEC
#  define O_CLOEXEC 0
#endif

#ifndef FD_CLOEXEC
#  define FD_CLOEXEC 1
#endif

// Report that the file FILENAME could not be opened.

static void open_failed(const char *filename,
                        stacktrail_error_callback error_callback, void *data,
                        int *does_not_exist) {
  // If DOES_NOT_EXIST is not NULL, then don't call ERROR_CALLBACK
  // if the file does not exist.  We treat lacking permission to
  // open the file as the file not existing; this case arises when
  // running the libgo syscall package tests as root.  On Windows, a name
  // that the code page cannot represent has characters that no name has.
  if (does_not_exist != NULL &&
      (errno == ENOENT || errno == EACCES ||
       (LIBSTACKTRAIL_IS(DOS_PATHS) && errno == EINVAL))) {
    *does_not_exist = errno;
  } else {
    error_callback(data, filename, errno);
  }
}

// Open a file for reading.

int stacktrail_open(const char *filename,
                    stacktrail_error_callback error_callback, void *data,
                    int *does_not_exist) {
  int descriptor;

  if (does_not_exist != NULL) {
    *does_not_exist = 0;
  }

  // O_BINARY and O_CLOEXEC are 0 where the system does not have them.
  // NOLINTNEXTLINE(misc-redundant-expression)
  descriptor = open(filename, (int)(O_RDONLY | O_BINARY | O_CLOEXEC));
  if (descriptor < 0) {
    open_failed(filename, error_callback, data, does_not_exist);
    return -1;
  }

#ifdef HAVE_FCNTL
  // Set FD_CLOEXEC just in case the kernel does not support
  // O_CLOEXEC. It doesn't matter if this fails for some reason.
  fcntl(descriptor, F_SETFD, FD_CLOEXEC);
#endif

  return descriptor;
}

#ifdef HAVE_WINDOWS_H

// Room in front of a path for the prefix that allows a long one, which is
// "\\\\?\\" or, instead of the first backslash, "\\\\?\\UNC".
enum { LONG_PATH_ROOM = 6 };

// The longest path of Windows, with the terminating zero.
enum { LONG_PATH_MAX = 32768 };

// Return where the name starts that opens PATH, which has LENGTH characters
// behind LONG_PATH_ROOM free ones.

static wchar_t *windows_long_path(wchar_t *path, size_t length) {
  static const wchar_t drive_prefix[] = {'\\', '\\', '?', '\\'};
  static const wchar_t server_prefix[] = {'\\', '\\', '?', '\\', 'U', 'N', 'C'};

  if (length < MAX_PATH) {
    return path;
  }
  if (path[1] == ':') {
    path -= sizeof drive_prefix / sizeof drive_prefix[0];
    memcpy(path, drive_prefix, sizeof drive_prefix);
  } else if (path[0] == '\\' && path[1] == '\\' && path[2] != '?') {
    path -= sizeof server_prefix / sizeof server_prefix[0] - 1;
    memcpy(path, server_prefix, sizeof server_prefix);
  }
  return path;
}

// Open the file PATH and report an error with a name that the code page may
// distort.

static int windows_open(struct stacktrail_state *state, const wchar_t *path,
                        stacktrail_error_callback error_callback, void *data,
                        int *does_not_exist) {
#  if LIBSTACKTRAIL_IS(OS_CYGWIN)
  // Cygwin takes Windows paths, in UTF-8.
  const UINT code_page = CP_UTF8;
#  else
  const UINT code_page = CP_ACP;
#  endif
  const int size =
      WideCharToMultiByte(code_page, 0, path, -1, NULL, 0, NULL, NULL);
  char *name;
  int descriptor;

  name = size <= 0 ? NULL
                   : (char *)stacktrail_alloc(state, (size_t)size,
                                              error_callback, data);
  if (name == NULL) {
    if (size <= 0) {
      error_callback(data, "could not convert the path of a module", 0);
    }
    return -1;
  }
  (void)WideCharToMultiByte(code_page, 0, path, -1, name, size, NULL, NULL);
#  if LIBSTACKTRAIL_IS(OS_CYGWIN)
  descriptor = stacktrail_open(name, error_callback, data, does_not_exist);
#  else
  descriptor = _wopen(path, O_RDONLY | O_BINARY);
  if (descriptor < 0) {
    open_failed(name, error_callback, data, does_not_exist);
  }
#  endif
  stacktrail_free(state, name, (size_t)size, error_callback, data);
  return descriptor;
}

// The path of a module, with room for a prefix in front of it.

struct module_path {
  wchar_t fixed[LONG_PATH_ROOM + MAX_PATH];
  // FIXED or, for a long path, memory for SIZE characters behind the room.
  wchar_t *start;
  size_t size;
  size_t length;
};

static void windows_release_path(struct stacktrail_state *state,
                                 const struct module_path *path,
                                 stacktrail_error_callback error_callback,
                                 void *data) {
  if (path->start != path->fixed) {
    stacktrail_free(state, path->start,
                    (LONG_PATH_ROOM + path->size) * sizeof *path->start,
                    error_callback, data);
  }
}

// Set *PATH to the path of MODULE, which the caller releases.  Return 0 after
// an error; then there is nothing to release.

static int windows_get_path(struct stacktrail_state *state, void *module,
                            struct module_path *path,
                            stacktrail_error_callback error_callback,
                            void *data) {
  char message[100];

  path->start = path->fixed;
  path->size = MAX_PATH;
  path->length = GetModuleFileNameW(
      (HMODULE)module, path->start + LONG_PATH_ROOM, (DWORD)path->size);
  if (path->length >= path->size) {
    path->size = LONG_PATH_MAX;
    path->start = ((wchar_t *)stacktrail_alloc(
        state, (LONG_PATH_ROOM + path->size) * sizeof *path->start,
        error_callback, data));
    if (path->start == NULL) {
      return 0;
    }
    path->length = GetModuleFileNameW(
        (HMODULE)module, path->start + LONG_PATH_ROOM, (DWORD)path->size);
  }
  if (path->length != 0 && path->length < path->size) {
    return 1;
  }

  // The code is not an errno value, so it cannot be the last argument.
  snprintf(message, sizeof message,
           "could not get the filename of a module: Windows error %lu",
           GetLastError());
  error_callback(data, message, 0);
  windows_release_path(state, path, error_callback, data);
  return 0;
}

// Open the file of MODULE.

int stacktrail_open_module(struct stacktrail_state *state, void *module,
                           stacktrail_error_callback error_callback, void *data,
                           int *does_not_exist) {
  struct module_path path;
  int descriptor;

  if (does_not_exist != NULL) {
    *does_not_exist = 0;
  }

  if (!windows_get_path(state, module, &path, error_callback, data)) {
    return -1;
  }
  descriptor = windows_open(
      state, windows_long_path(path.start + LONG_PATH_ROOM, path.length),
      error_callback, data, does_not_exist);
  windows_release_path(state, &path, error_callback, data);
  return descriptor;
}

// Return the path of MODULE in UTF-8.

char *stacktrail_module_path(struct stacktrail_state *state, void *module,
                             stacktrail_error_callback error_callback,
                             void *data) {
  struct module_path path;
  const wchar_t *wide;
  char *name = NULL;
  int size;

  if (!windows_get_path(state, module, &path, error_callback, data)) {
    return NULL;
  }
  wide = path.start + LONG_PATH_ROOM;
  size = WideCharToMultiByte(CP_UTF8, 0, wide, -1, NULL, 0, NULL, NULL);
  if (size <= 0) {
    error_callback(data, "could not convert the path of a module", 0);
  } else {
    name = (char *)stacktrail_alloc(state, (size_t)size, error_callback, data);
  }
  if (name != NULL) {
    (void)WideCharToMultiByte(CP_UTF8, 0, wide, -1, name, size, NULL, NULL);
  }
  windows_release_path(state, &path, error_callback, data);
  return name;
}

#endif  // defined(HAVE_WINDOWS_H)

// Close DESCRIPTOR.

int stacktrail_close(int descriptor, stacktrail_error_callback error_callback,
                     void *data) {
  if (close(descriptor) < 0) {
    error_callback(data, "close", errno);
    return 0;
  }
  return 1;
}
