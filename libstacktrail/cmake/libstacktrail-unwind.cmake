# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

include(CheckCSourceCompiles)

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
  if(NOT "$CACHE{LIBSTACKTRAIL_HAVE_UNWIND}" STREQUAL "" AND NOT $CACHE{LIBSTACKTRAIL_HAVE_UNWIND})
    set(keys "")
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
