# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

include(CheckCSourceCompiles)

set(LIBSTACKTRAIL_UNWINDER "auto" CACHE STRING
  "What walks the stack: auto, unwindtrail or compiler (its <unwind.h>)")
set_property(CACHE LIBSTACKTRAIL_UNWINDER PROPERTY STRINGS auto unwindtrail compiler)

# Chooses what walks the stack. unwindtrail comes from the workspace or is
# installed; "auto" uses the <unwind.h> of the compiler if there is none.
# Sets LIBSTACKTRAIL_HAVE_UNWIND, libstacktrail_unwind_libraries, HAVE_GETIPINFO
# and HAVE_UNWINDTRAIL.
#
# Some C drivers leave the unwinder to the application. Test a real link,
# even with a toolchain that normally checks by building a static archive.
# Each set of libraries needs its own cache entries for both checks.
# -DLIBSTACKTRAIL_HAVE_UNWIND=OFF skips them all. The empty value is the failed
# check of an older version in the same build tree, which must not count.
function(libstacktrail_find_unwinder)
  set(CMAKE_TRY_COMPILE_TARGET_TYPE EXECUTABLE)
  set(libs_DEFAULT "")
  set(libs_GCC_S gcc_s)
  set(libs_UNWIND unwind)
  set(libs_CXXABI c++abi)
  set(libs_CXXABI_PTHREAD c++abi pthread)
  set(keys DEFAULT GCC_S UNWIND CXXABI CXXABI_PTHREAD)
  set(HAVE_UNWINDTRAIL OFF PARENT_SCOPE)
  if(NOT LIBSTACKTRAIL_UNWINDER MATCHES "^(auto|unwindtrail|compiler)$")
    message(FATAL_ERROR "LIBSTACKTRAIL_UNWINDER must be auto, unwindtrail or compiler, "
                        "not '${LIBSTACKTRAIL_UNWINDER}'")
  endif()
  if(NOT "$CACHE{LIBSTACKTRAIL_HAVE_UNWIND}" STREQUAL "" AND NOT $CACHE{LIBSTACKTRAIL_HAVE_UNWIND})
    set(keys "")
  elseif(NOT LIBSTACKTRAIL_UNWINDER STREQUAL "compiler")
    if(NOT TARGET unwindtrail::itanium)
      if(LIBSTACKTRAIL_UNWINDER STREQUAL "unwindtrail")
        find_package(libunwindtrail 1.0 CONFIG REQUIRED)
      else()
        find_package(libunwindtrail 1.0 CONFIG QUIET)
      endif()
    endif()
    if(TARGET unwindtrail::itanium OR libunwindtrail_FOUND)
      # Its own configuration has found the unwinder of the system. It always
      # has _Unwind_GetIPInfo().
      set(libstacktrail_unwind_libraries unwindtrail::itanium PARENT_SCOPE)
      set(LIBSTACKTRAIL_HAVE_UNWIND ON PARENT_SCOPE)
      set(HAVE_GETIPINFO ON PARENT_SCOPE)
      set(HAVE_UNWINDTRAIL ON PARENT_SCOPE)
      return()
    endif()
  endif()
  foreach(key IN LISTS keys)
    set(CMAKE_REQUIRED_LIBRARIES "${libs_${key}}")
    check_c_source_compiles("
      #include <unwind.h>
      static _Unwind_Reason_Code f(struct _Unwind_Context *c, void *p) {
        (void)p;
        return _Unwind_GetIP(c) ? _URC_NO_REASON : _URC_END_OF_STACK;
      }
      int main(void) { return (int)_Unwind_Backtrace(f, 0); }"
      LIBSTACKTRAIL_UNWIND_${key})
    if(LIBSTACKTRAIL_UNWIND_${key})
      check_c_source_compiles("
        #include <unwind.h>
        struct _Unwind_Context *context;
        int main(void) { int before = 0; return (int)_Unwind_GetIPInfo(context, &before); }"
        LIBSTACKTRAIL_GETIPINFO_${key})
      set(libstacktrail_unwind_libraries "${CMAKE_REQUIRED_LIBRARIES}" PARENT_SCOPE)
      set(LIBSTACKTRAIL_HAVE_UNWIND ON PARENT_SCOPE)
      set(HAVE_GETIPINFO "${LIBSTACKTRAIL_GETIPINFO_${key}}" PARENT_SCOPE)
      return()
    endif()
  endforeach()
  set(LIBSTACKTRAIL_HAVE_UNWIND OFF PARENT_SCOPE)
  set(HAVE_GETIPINFO OFF PARENT_SCOPE)
  set(libstacktrail_unwind_libraries "" PARENT_SCOPE)
endfunction()
