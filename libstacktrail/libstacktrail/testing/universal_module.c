// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// A shared library for two variants of a processor that
// macho/macho_universal.test.c loads. The function is at another address in
// each of them.

#include <libstacktrail/private/platform_config.h>

#if LIBSTACKTRAIL_IS(CPU_VARIANT)
extern void universal_module_filler(void);
void universal_module_filler(void) { __asm__ volatile(".space 0x1000"); }
#endif

extern int universal_module_function(int value);
int universal_module_function(int value) { return value + 1; }

// Behind the functions: the reader does not report the last symbol of a file.
extern int universal_module_data;
int universal_module_data = 1;
