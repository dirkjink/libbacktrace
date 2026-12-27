// SPDX-FileCopyrightText: 2012-2018 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Filename header for libstacktrail library.

#pragma once

#include <libstacktrail/private/platform_config.h>

#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#if LIBSTACKTRAIL_IS(DOS_PATHS)
#  define IS_DIR_SEPARATOR(c) ((c) == '/' || (c) == '\\')
#  define HAS_DRIVE_SPEC(f) ((f)[0] != '\0' && (f)[1] == ':')
#  define IS_ABSOLUTE_PATH(f) (IS_DIR_SEPARATOR((f)[0]) || HAS_DRIVE_SPEC(f))
#else
#  define IS_DIR_SEPARATOR(c) ((c) == '/')
#  define IS_ABSOLUTE_PATH(f) (IS_DIR_SEPARATOR((f)[0]))
#endif

// On NetBSD curproc/file can be the executable's vnode. Opening it works,
// but looking beside it for a debug file would search procfs. The mount
// point can be anywhere. Only use another name for the very same file.
static inline int stacktrail_is_procfs_file(const char *filename) {
  static const char suffix[] = "/curproc/file";
  const size_t len = strlen(filename);

  return len >= sizeof suffix - 1 &&
         strcmp(filename + len - (sizeof suffix - 1), suffix) == 0;
}

static inline int stacktrail_same_file(int descriptor, const char *path) {
  struct stat opened;
  struct stat named;

  return fstat(descriptor, &opened) == 0 && stat(path, &named) == 0 &&
         opened.st_dev == named.st_dev && opened.st_ino == named.st_ino;
}
