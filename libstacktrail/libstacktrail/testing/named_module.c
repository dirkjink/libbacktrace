// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// A shared library that elf/elf_dlopen.test.c loads. The build compiles it
// twice, with another name for the function, MODULE_FUNCTION.

extern int MODULE_FUNCTION(int value);

int MODULE_FUNCTION(int value) { return value + 1; }
