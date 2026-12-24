// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// Not a test: the input of the test
// libbacktrace.private.platform_config.not-included in
// cmake/libbacktrace-unit-tests.cmake, which passes only if this file does
// not compile. It reads a flag without including
// <libbacktrace/private/platform_config.h>, the mistake that an #ifdef would
// let pass (rule PLAT-5).
#if LIBBACKTRACE_IS(DOS_PATHS)
int main(void) { return 0; }
#endif
