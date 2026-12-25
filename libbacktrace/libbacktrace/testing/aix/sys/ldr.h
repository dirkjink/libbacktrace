// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// The part of <sys/ldr.h> of AIX that xcoff/xcoff.c uses, so that the reader
// of loaded modules is compiled and tested on other systems. The layout is
// that of a 64-bit program, without the members that nobody reads.

#pragma once

#define L_GETINFO 2

struct ld_info {
  unsigned int ldinfo_next;  // Offset of the next entry, or 0.
  void *ldinfo_textorg;      // Load address of the module.
  char ldinfo_filename[1];   // Path and member name, each with a zero byte.
};

extern int loadquery(int flags, void *buffer, unsigned int length);
