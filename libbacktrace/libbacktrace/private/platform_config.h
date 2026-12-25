// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

// Internal: the one file of libbacktrace that tests the macros the compiler
// and the platform predefine (_WIN32, __GNUC__, __x86_64__, ...), rule
// PLAT-4. Everything else reads its flags through LIBBACKTRACE_IS() (rule
// PLAT-5):
//
//   #if LIBBACKTRACE_IS(DOS_PATHS)
//
// A flag name that does not exist, or a file that uses LIBBACKTRACE_IS()
// without including this header, does not compile. An #ifdef would compile
// and silently take the wrong branch.
//
// Only what the code needs is here. What a system offers (functions,
// headers) is found out by the configure checks and is in config.h; an
// operating system that is not mentioned here is therefore no error.
#define LIBBACKTRACE_CAT_IMPL(a, b) a##b
#define LIBBACKTRACE_CAT(a, b) LIBBACKTRACE_CAT_IMPL(a, b)
#define LIBBACKTRACE_IS(flag) (LIBBACKTRACE_CAT(LIBBACKTRACE_FLAG_, flag)())

// The code uses attributes and builtin functions of GCC. Clang has them as
// well and defines __GNUC__ for that reason.
#if !defined(__GNUC__)
#  error "libbacktrace: unsupported compiler (GCC, Clang)"
#endif

// File names may contain backslashes and a drive letter.
#if defined(_WIN32) || defined(__CYGWIN__) || defined(__MSDOS__) || \
    defined(__OS2__)
#  define LIBBACKTRACE_FLAG_DOS_PATHS() 1
#else
#  define LIBBACKTRACE_FLAG_DOS_PATHS() 0
#endif

// Function descriptors with position independent data: the segments of a
// module are loaded at independent addresses.
#if defined(__FDPIC__)
#  define LIBBACKTRACE_FLAG_ABI_FDPIC() 1
#else
#  define LIBBACKTRACE_FLAG_ABI_FDPIC() 0
#endif

#if defined(__hpux__)
#  define LIBBACKTRACE_FLAG_OS_HPUX() 1
#else
#  define LIBBACKTRACE_FLAG_OS_HPUX() 0
#endif

// Windows programs with the file functions of a Unix system.
#if defined(__CYGWIN__)
#  define LIBBACKTRACE_FLAG_OS_CYGWIN() 1
#else
#  define LIBBACKTRACE_FLAG_OS_CYGWIN() 0
#endif

// Processor: at most one flag is true. Only the ones that Mach-O files and
// the unwinder need are known.
#if defined(__x86_64__)
#  define LIBBACKTRACE_FLAG_CPU_X86_64() 1
#else
#  define LIBBACKTRACE_FLAG_CPU_X86_64() 0
#endif
#if defined(__i386__)
#  define LIBBACKTRACE_FLAG_CPU_X86() 1
#else
#  define LIBBACKTRACE_FLAG_CPU_X86() 0
#endif
#if defined(__aarch64__)
#  define LIBBACKTRACE_FLAG_CPU_ARM64() 1
#else
#  define LIBBACKTRACE_FLAG_CPU_ARM64() 0
#endif
#if defined(__arm__)
#  define LIBBACKTRACE_FLAG_CPU_ARM() 1
#else
#  define LIBBACKTRACE_FLAG_CPU_ARM() 0
#endif
#if defined(__ppc64__)
#  define LIBBACKTRACE_FLAG_CPU_PPC64() 1
#else
#  define LIBBACKTRACE_FLAG_CPU_PPC64() 0
#endif
#if defined(__ppc__) && !defined(__ppc64__)
#  define LIBBACKTRACE_FLAG_CPU_PPC() 1
#else
#  define LIBBACKTRACE_FLAG_CPU_PPC() 0
#endif

// Byte order: at most one flag is true.
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#  define LIBBACKTRACE_FLAG_ORDER_LITTLE() 1
#else
#  define LIBBACKTRACE_FLAG_ORDER_LITTLE() 0
#endif
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#  define LIBBACKTRACE_FLAG_ORDER_BIG() 1
#else
#  define LIBBACKTRACE_FLAG_ORDER_BIG() 0
#endif
