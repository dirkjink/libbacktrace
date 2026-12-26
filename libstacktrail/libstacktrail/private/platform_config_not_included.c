// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// Not a test: the input of the test
// libstacktrail.private.platform_config.not-included in
// cmake/libstacktrail-unit-tests.cmake, which passes only if this file does
// not compile. It reads a flag without including
// <libstacktrail/private/platform_config.h>, the mistake that an #ifdef would
// let pass (rule PLAT-5).
#if LIBSTACKTRAIL_IS(DOS_PATHS)
int main(void) { return 0; }
#endif
