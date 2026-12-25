# SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

# Finds out what the target offers: the headers and functions, and with them
# which of the alternative sources to compile. Sets the variables of
# libbacktrace/private/config.h.in and libbacktrace/backtrace_supported.h.in,
# and libbacktrace_*_sources. Needs libbacktrace_platform, the object file
# format, which the package root chooses.
#
# The unwinder, the way to read files and the allocator are chosen here and
# not by platform directories (PLAT-1): they vary independently of the object
# file format and of each other. Cygwin, for example, has PE/COFF and mmap().

include(CheckCCompilerFlag)
include(CheckCSourceCompiles)
include(CheckFunctionExists)
include(CheckIncludeFile)
include(CheckIncludeFiles)
include(CheckSymbolExists)
include(CMakePushCheckState)

cmake_push_check_state(RESET)
set(CMAKE_REQUIRED_DEFINITIONS ${libbacktrace_feature_macros})
list(TRANSFORM CMAKE_REQUIRED_DEFINITIONS PREPEND "-D")

# --- Size of an address -----------------------------------------------------------
math(EXPR libbacktrace_bits "${CMAKE_SIZEOF_VOID_P} * 8")
set(libbacktrace_elf_size unused)
set(libbacktrace_xcoff_size unused)
if(libbacktrace_platform STREQUAL "elf")
  set(libbacktrace_elf_size ${libbacktrace_bits})
elseif(libbacktrace_platform STREQUAL "xcoff")
  set(libbacktrace_xcoff_size ${libbacktrace_bits})
endif()

# --- Stack unwinding --------------------------------------------------------------
check_c_source_compiles("
  #include <unwind.h>
  static _Unwind_Reason_Code f(struct _Unwind_Context *c, void *p) { (void)c; (void)p; return _URC_NO_REASON; }
  int main(void) { return (int)_Unwind_Backtrace(f, 0); }" LIBBACKTRACE_HAVE_UNWIND)
check_c_source_compiles("
  #include <unwind.h>
  struct _Unwind_Context *context;
  int main(void) { int before = 0; return (int)_Unwind_GetIPInfo(context, &before); }" HAVE_GETIPINFO)
if(LIBBACKTRACE_HAVE_UNWIND)
  set(libbacktrace_unwind_sources libbacktrace/backtrace.c libbacktrace/simple.c)
else()
  set(libbacktrace_unwind_sources libbacktrace/nounwind.c)
endif()
check_c_compiler_flag(-funwind-tables LIBBACKTRACE_HAVE_UNWIND_TABLES)

# --- Atomic builtins --------------------------------------------------------------
check_c_source_compiles("
  int i;
  int main(void) {
    (void)__sync_bool_compare_and_swap(&i, i, i);
    (void)__sync_lock_test_and_set(&i, 1);
    __sync_lock_release(&i);
    return 0;
  }" HAVE_SYNC_FUNCTIONS)
check_c_source_compiles("
  int i;
  int main(void) {
    (void)__atomic_load_n(&i, __ATOMIC_ACQUIRE);
    __atomic_store_n(&i, 1, __ATOMIC_RELEASE);
    return 0;
  }" HAVE_ATOMIC_FUNCTIONS)

# --- Reading files and allocating memory ------------------------------------------
check_symbol_exists(mmap "sys/mman.h" LIBBACKTRACE_HAVE_MMAP)
check_c_source_compiles("
  #include <sys/mman.h>
  #if !defined(MAP_ANONYMOUS) && !defined(MAP_ANON)
  #error no MAP_ANONYMOUS
  #endif
  int main(void) { return 0; }" LIBBACKTRACE_HAVE_MAP_ANONYMOUS)
if(LIBBACKTRACE_HAVE_MMAP)
  set(libbacktrace_view_sources libbacktrace/mmapio.c)
else()
  set(libbacktrace_view_sources libbacktrace/read.c)
endif()
if(LIBBACKTRACE_HAVE_MMAP AND LIBBACKTRACE_HAVE_MAP_ANONYMOUS)
  set(libbacktrace_alloc_sources libbacktrace/mmap.c)
else()
  set(libbacktrace_alloc_sources libbacktrace/alloc.c)
endif()

# --- Headers, functions and variables ---------------------------------------------
check_include_file(link.h HAVE_LINK_H)
check_include_file(sys/link.h HAVE_SYS_LINK_H)
check_include_file(mach-o/dyld.h HAVE_MACH_O_DYLD_H)
check_include_file(windows.h HAVE_WINDOWS_H)
check_include_files("windows.h;tlhelp32.h" HAVE_TLHELP32_H)
if(HAVE_LINK_H)
  check_symbol_exists(dl_iterate_phdr "link.h" HAVE_DL_ITERATE_PHDR)
elseif(HAVE_SYS_LINK_H)
  check_symbol_exists(dl_iterate_phdr "sys/link.h" HAVE_DL_ITERATE_PHDR)
endif()
check_symbol_exists(loadquery "sys/ldr.h" HAVE_LOADQUERY)
check_symbol_exists(fcntl "fcntl.h" HAVE_FCNTL)
check_symbol_exists(strnlen "string.h" HAVE_DECL_STRNLEN)
check_symbol_exists(getpagesize "unistd.h" HAVE_DECL_GETPAGESIZE)
check_symbol_exists(lstat "sys/stat.h" HAVE_LSTAT)
check_symbol_exists(readlink "unistd.h" HAVE_READLINK)
check_symbol_exists(getexecname "stdlib.h" HAVE_GETEXECNAME)
check_symbol_exists(_pgmptr "stdlib.h" HAVE_DECL__PGMPTR)
check_symbol_exists(clock_gettime "time.h" HAVE_CLOCK_GETTIME)
foreach(name IN ITEMS KERN_PROC KERN_PROC_ARGS)
  check_c_source_compiles("
    #include <sys/types.h>
    #include <sys/sysctl.h>
    int main(void) { int mib[] = {CTL_KERN, ${name}, KERN_PROC_PATHNAME}; return mib[0]; }" HAVE_${name})
endforeach()
# With FDPIC the segments of a module are loaded independently of each other, so
# there is no address of a module that stands for the addresses in the file.
check_c_source_compiles("
  #ifdef __FDPIC__
  #  error FDPIC
  #endif
  int main(void) { return 0; }" LIBBACKTRACE_HAVE_NO_FDPIC)
cmake_pop_check_state()

# --- What the public header backtrace_supported.h says ----------------------------
# A reader for another format than the target's never finds the debug
# information of the running program.
if(LIBBACKTRACE_HAVE_UNWIND AND libbacktrace_platform_is_native)
  set(BACKTRACE_SUPPORTED 1)
else()
  set(BACKTRACE_SUPPORTED 0)
endif()
if(libbacktrace_alloc_sources STREQUAL "libbacktrace/alloc.c")
  set(BACKTRACE_USES_MALLOC 1)
else()
  set(BACKTRACE_USES_MALLOC 0)
endif()
if(HAVE_SYNC_FUNCTIONS)
  set(BACKTRACE_SUPPORTS_THREADS 1)
else()
  set(BACKTRACE_SUPPORTS_THREADS 0)
endif()
if(libbacktrace_platform MATCHES "^(pecoff|xcoff)$")
  set(BACKTRACE_SUPPORTS_DATA 0)
else()
  set(BACKTRACE_SUPPORTS_DATA 1)
endif()
if(LIBBACKTRACE_HAVE_NO_FDPIC)
  set(BACKTRACE_SUPPORTS_FILE_ONLY 1)
else()
  set(BACKTRACE_SUPPORTS_FILE_ONLY 0)
endif()
message(STATUS "libbacktrace: platform ${libbacktrace_platform}, sources ${libbacktrace_unwind_sources} "
               "${libbacktrace_view_sources} ${libbacktrace_alloc_sources}")
