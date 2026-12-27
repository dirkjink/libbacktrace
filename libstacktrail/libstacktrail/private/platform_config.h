// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

// Internal: the one file of libstacktrail that tests the macros the compiler
// and the platform predefine (_WIN32, __GNUC__, __x86_64__, ...), rule
// PLAT-4. Everything else reads its flags through LIBSTACKTRAIL_IS() (rule
// PLAT-5):
//
//   #if LIBSTACKTRAIL_IS(DOS_PATHS)
//
// A flag name that does not exist, or a file that uses LIBSTACKTRAIL_IS()
// without including this header, does not compile. An #ifdef would compile
// and silently take the wrong branch.
//
// Only what the code needs is here. What a system offers (functions,
// headers) is found out by the configure checks and is in config.h; an
// operating system that is not mentioned here is therefore no error.
#define LIBSTACKTRAIL_CAT_IMPL(a, b) a##b
#define LIBSTACKTRAIL_CAT(a, b) LIBSTACKTRAIL_CAT_IMPL(a, b)
#define LIBSTACKTRAIL_IS(flag) (LIBSTACKTRAIL_CAT(LIBSTACKTRAIL_FLAG_, flag)())

// MSVC, and Clang when it builds for MSVC (clang-cl, or a target such as
// x86_64-pc-windows-msvc): programs have another way to walk the stack, and
// their debug information is in PDB files, which the library does not read.
// First, because Clang can define __GNUC__ there too.
#if defined(_MSC_VER)
#  error "libstacktrail: MSVC is not supported, use GCC or Clang (MinGW-w64)"
// The code uses attributes and builtin functions of GCC. Clang has them as
// well and defines __GNUC__ for that reason.
#elif !defined(__GNUC__)
#  error "libstacktrail: unsupported compiler, use GCC or Clang"
#endif

// File names may contain backslashes and a drive letter.
#if defined(_WIN32) || defined(__CYGWIN__)
#  define LIBSTACKTRAIL_FLAG_DOS_PATHS() 1
#else
#  define LIBSTACKTRAIL_FLAG_DOS_PATHS() 0
#endif

// Function descriptors with position independent data: the segments of a
// module are loaded at independent addresses.
#if defined(__FDPIC__)
#  define LIBSTACKTRAIL_FLAG_ABI_FDPIC() 1
#else
#  define LIBSTACKTRAIL_FLAG_ABI_FDPIC() 0
#endif

// Windows programs with the file functions of a Unix system.
#if defined(__CYGWIN__)
#  define LIBSTACKTRAIL_FLAG_OS_CYGWIN() 1
#else
#  define LIBSTACKTRAIL_FLAG_OS_CYGWIN() 0
#endif

// The same sysctl constants have different meanings on these systems.
#if defined(__DragonFly__)
#  define LIBSTACKTRAIL_FLAG_OS_DRAGONFLY() 1
#else
#  define LIBSTACKTRAIL_FLAG_OS_DRAGONFLY() 0
#endif
#if defined(__FreeBSD__)
#  define LIBSTACKTRAIL_FLAG_OS_FREEBSD() 1
#else
#  define LIBSTACKTRAIL_FLAG_OS_FREEBSD() 0
#endif
#if defined(__NetBSD__)
#  define LIBSTACKTRAIL_FLAG_OS_NETBSD() 1
#else
#  define LIBSTACKTRAIL_FLAG_OS_NETBSD() 0
#endif
#if defined(__OpenBSD__)
#  define LIBSTACKTRAIL_FLAG_OS_OPENBSD() 1
#else
#  define LIBSTACKTRAIL_FLAG_OS_OPENBSD() 0
#endif

// Processor: at most one flag is true. Only the ones that Mach-O files and
// the unwinder need are known.
#if defined(__x86_64__)
#  define LIBSTACKTRAIL_FLAG_CPU_X86_64() 1
#else
#  define LIBSTACKTRAIL_FLAG_CPU_X86_64() 0
#endif
#if defined(__i386__)
#  define LIBSTACKTRAIL_FLAG_CPU_X86() 1
#else
#  define LIBSTACKTRAIL_FLAG_CPU_X86() 0
#endif
#if defined(__aarch64__)
#  define LIBSTACKTRAIL_FLAG_CPU_ARM64() 1
#else
#  define LIBSTACKTRAIL_FLAG_CPU_ARM64() 0
#endif
// The second variant of the processor that a Mach-O file can contain.  The flag
// of the processor is 1 as well.
#if defined(__arm64e__) || defined(__x86_64h__)
#  define LIBSTACKTRAIL_FLAG_CPU_VARIANT() 1
#else
#  define LIBSTACKTRAIL_FLAG_CPU_VARIANT() 0
#endif
#if defined(__arm__)
#  define LIBSTACKTRAIL_FLAG_CPU_ARM() 1
#else
#  define LIBSTACKTRAIL_FLAG_CPU_ARM() 0
#endif
#if defined(__ppc64__)
#  define LIBSTACKTRAIL_FLAG_CPU_PPC64() 1
#else
#  define LIBSTACKTRAIL_FLAG_CPU_PPC64() 0
#endif
#if defined(__ppc__) && !defined(__ppc64__)
#  define LIBSTACKTRAIL_FLAG_CPU_PPC() 1
#else
#  define LIBSTACKTRAIL_FLAG_CPU_PPC() 0
#endif

// Byte order: at most one flag is true.
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#  define LIBSTACKTRAIL_FLAG_ORDER_LITTLE() 1
#else
#  define LIBSTACKTRAIL_FLAG_ORDER_LITTLE() 0
#endif
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#  define LIBSTACKTRAIL_FLAG_ORDER_BIG() 1
#else
#  define LIBSTACKTRAIL_FLAG_ORDER_BIG() 0
#endif
