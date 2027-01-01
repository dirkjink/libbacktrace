# SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

# Finds out what the target offers: the headers and functions, and with them
# which of the alternative sources to compile. Sets the variables of
# libstacktrail/private/config.h.in and libstacktrail/stacktrail_supported.h.in,
# and libstacktrail_*_sources. Needs libstacktrail_platform, the object file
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
set(CMAKE_REQUIRED_DEFINITIONS ${libstacktrail_feature_macros})
list(TRANSFORM CMAKE_REQUIRED_DEFINITIONS PREPEND "-D")

# --- Size of an address -----------------------------------------------------------
math(EXPR libstacktrail_bits "${CMAKE_SIZEOF_VOID_P} * 8")
set(libstacktrail_elf_size unused)
if(libstacktrail_platform STREQUAL "elf")
  set(libstacktrail_elf_size ${libstacktrail_bits})
endif()

# --- Stack unwinding --------------------------------------------------------------
include(${CMAKE_CURRENT_LIST_DIR}/libstacktrail-unwind.cmake)
libstacktrail_find_unwinder()
if(LIBSTACKTRAIL_HAVE_UNWIND)
  set(libstacktrail_unwind_sources libstacktrail/stacktrail.c libstacktrail/simple.c)
else()
  set(libstacktrail_unwind_sources libstacktrail/nounwind.c)
endif()
check_c_compiler_flag(-funwind-tables LIBSTACKTRAIL_HAVE_UNWIND_TABLES)

# --- Atomic builtins --------------------------------------------------------------
check_c_source_compiles("
  int i;
  int main(void) {
    (void)__sync_bool_compare_and_swap(&i, i, i);
    (void)__sync_lock_test_and_set(&i, 1);
    __sync_lock_release(&i);
    __atomic_store_n(&i, 1, __ATOMIC_RELEASE);
    return __atomic_load_n(&i, __ATOMIC_ACQUIRE);
  }" LIBSTACKTRAIL_HAVE_ATOMIC_BUILTINS)
if(NOT LIBSTACKTRAIL_HAVE_ATOMIC_BUILTINS)
  message(FATAL_ERROR "libstacktrail needs a compiler with the builtins __sync_* and __atomic_*")
endif()

# --- Reading files and allocating memory ------------------------------------------
check_symbol_exists(mmap "sys/mman.h" LIBSTACKTRAIL_HAVE_MMAP)
check_c_source_compiles("
  #include <sys/mman.h>
  #if !defined(MAP_ANONYMOUS) && !defined(MAP_ANON)
  #error no MAP_ANONYMOUS
  #endif
  int main(void) { return 0; }" LIBSTACKTRAIL_HAVE_MAP_ANONYMOUS)
check_symbol_exists(VirtualAlloc "windows.h" LIBSTACKTRAIL_HAVE_VIRTUAL_ALLOC)
if(LIBSTACKTRAIL_HAVE_MMAP)
  set(libstacktrail_view_sources libstacktrail/mmapio.c)
else()
  set(libstacktrail_view_sources libstacktrail/read.c)
endif()
if(LIBSTACKTRAIL_HAVE_MMAP AND LIBSTACKTRAIL_HAVE_MAP_ANONYMOUS)
  set(libstacktrail_alloc_sources libstacktrail/mmap.c)
elseif(LIBSTACKTRAIL_HAVE_VIRTUAL_ALLOC)
  # The same allocator with the function of Windows. Cygwin has mmap().
  set(libstacktrail_alloc_sources libstacktrail/mmap.c)
  set(USE_VIRTUAL_ALLOC 1)
else()
  set(libstacktrail_alloc_sources libstacktrail/alloc.c)
endif()

# --- Headers, functions and variables ---------------------------------------------
check_include_file(link.h HAVE_LINK_H)
check_include_file(sys/link.h HAVE_SYS_LINK_H)
check_include_file(mach-o/dyld.h HAVE_MACH_O_DYLD_H)
check_include_file(windows.h HAVE_WINDOWS_H)
check_include_files("windows.h;psapi.h" HAVE_PSAPI_H)
if(HAVE_LINK_H)
  check_symbol_exists(dl_iterate_phdr "link.h" HAVE_DL_ITERATE_PHDR)
elseif(HAVE_SYS_LINK_H)
  check_symbol_exists(dl_iterate_phdr "sys/link.h" HAVE_DL_ITERATE_PHDR)
endif()
# glibc 2.35 and later: finds a module without a lock.
check_symbol_exists(_dl_find_object "dlfcn.h" HAVE_DL_FIND_OBJECT)
check_symbol_exists(fcntl "fcntl.h" HAVE_FCNTL)
check_symbol_exists(strnlen "string.h" HAVE_DECL_STRNLEN)
check_symbol_exists(getpagesize "unistd.h" HAVE_DECL_GETPAGESIZE)
check_symbol_exists(lstat "sys/stat.h" HAVE_LSTAT)
check_symbol_exists(readlink "unistd.h" HAVE_READLINK)
check_symbol_exists(getexecname "stdlib.h" HAVE_GETEXECNAME)
check_symbol_exists(_pgmptr "stdlib.h" HAVE_DECL_PGMPTR)

# A declaration alone does not establish that the C library exports it.
block()
  set(CMAKE_TRY_COMPILE_TARGET_TYPE EXECUTABLE)
  check_c_source_compiles("
    #include <limits.h>
    #include <unistd.h>
    int main(void) {
      char path[PATH_MAX];
      _Static_assert(_Generic(&getexecpath, int (*)(char *, size_t): 1, default: 0),
                     \"unexpected getexecpath signature\");
      return getexecpath(path, sizeof path);
    }" HAVE_GETEXECPATH)
  # Both MIBs can compile. fileline.c selects the one the kernel accepts.
  set(libstacktrail_mib_KERN_PROC "KERN_PROC, KERN_PROC_PATHNAME, -1")
  set(libstacktrail_mib_KERN_PROC_ARGS "KERN_PROC_ARGS, -1, KERN_PROC_PATHNAME")
  foreach(name IN ITEMS KERN_PROC KERN_PROC_ARGS)
    check_c_source_compiles("
      #include <limits.h>
      #include <sys/types.h>
      #include <sys/sysctl.h>
      int main(void) {
        int mib[] = {CTL_KERN, ${libstacktrail_mib_${name}}};
        char path[PATH_MAX];
        size_t size = sizeof path;
        return sysctl(mib, 4, path, &size, 0, 0);
      }" HAVE_${name})
  endforeach()
endblock()

# With FDPIC the segments of a module are loaded independently of each other, so
# there is no address of a module that stands for the addresses in the file.
check_c_source_compiles("
  #ifdef __FDPIC__
  #  error FDPIC
  #endif
  int main(void) { return 0; }" LIBSTACKTRAIL_HAVE_NO_FDPIC)
cmake_pop_check_state()

# --- What the public header stacktrail_supported.h says ----------------------------
# A reader for another format than the target's never finds the debug
# information of the running program.
if(LIBSTACKTRAIL_HAVE_UNWIND AND libstacktrail_platform_is_native)
  set(STACKTRAIL_SUPPORTED 1)
else()
  set(STACKTRAIL_SUPPORTED 0)
endif()
if(libstacktrail_alloc_sources STREQUAL "libstacktrail/alloc.c")
  set(STACKTRAIL_USES_MALLOC 1)
else()
  set(STACKTRAIL_USES_MALLOC 0)
endif()
set(STACKTRAIL_SUPPORTS_THREADS 1)
if(libstacktrail_platform STREQUAL "pecoff")
  set(STACKTRAIL_SUPPORTS_DATA 0)
else()
  set(STACKTRAIL_SUPPORTS_DATA 1)
endif()
if(LIBSTACKTRAIL_HAVE_NO_FDPIC)
  set(STACKTRAIL_SUPPORTS_FILE_ONLY 1)
else()
  set(STACKTRAIL_SUPPORTS_FILE_ONLY 0)
endif()
if(HAVE_UNWINDTRAIL)
  set(libstacktrail_unwinder unwindtrail)
elseif(LIBSTACKTRAIL_HAVE_UNWIND)
  set(libstacktrail_unwinder compiler)
else()
  set(libstacktrail_unwinder none)
endif()
message(STATUS "libstacktrail: unwinder ${libstacktrail_unwinder}, platform ${libstacktrail_platform}, sources ${libstacktrail_unwind_sources} "
               "${libstacktrail_view_sources} ${libstacktrail_alloc_sources}")
