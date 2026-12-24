// SPDX-FileCopyrightText: 2012-2018 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Filename header for libbacktrace library.

#pragma once

#include <libbacktrace/private/platform_config.h>

#if LIBBACKTRACE_IS(DOS_PATHS)
#  define IS_DIR_SEPARATOR(c) ((c) == '/' || (c) == '\\')
#  define HAS_DRIVE_SPEC(f) ((f)[0] != '\0' && (f)[1] == ':')
#  define IS_ABSOLUTE_PATH(f) (IS_DIR_SEPARATOR((f)[0]) || HAS_DRIVE_SPEC(f))
#else
#  define IS_DIR_SEPARATOR(c) ((c) == '/')
#  define IS_ABSOLUTE_PATH(f) (IS_DIR_SEPARATOR((f)[0]))
#endif
