# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

cmake_minimum_required(VERSION 3.28...4.4)
include(${CMAKE_CURRENT_LIST_DIR}/libstacktrail-unwind.cmake)

# Supply cached link results so all combinations run on every host.
foreach(key IN ITEMS DEFAULT GCC_S UNWIND CXXABI CXXABI_PTHREAD)
  set(LIBSTACKTRAIL_UNWIND_${key} OFF)
  set(LIBSTACKTRAIL_GETIPINFO_${key} OFF)
endforeach()

# Stands for an installed unwindtrail, whose package cannot be loaded in a script.
set(installed OFF)
function(find_package name)
  if(NOT name STREQUAL "libunwindtrail")
    message(FATAL_ERROR "Unexpected find_package(${name})")
  endif()
  set(libunwindtrail_FOUND ${installed} PARENT_SCOPE)
endfunction()

function(check_selection available libraries ipinfo)
  libstacktrail_find_unwinder()
  set(unwindtrail OFF)
  if(libraries STREQUAL "unwindtrail::itanium")
    set(unwindtrail ON)
  endif()
  if(NOT HAVE_UNWINDTRAIL STREQUAL unwindtrail)
    message(FATAL_ERROR "Expected HAVE_UNWINDTRAIL ${unwindtrail}, got ${HAVE_UNWINDTRAIL}.")
  endif()
  if(NOT LIBSTACKTRAIL_HAVE_UNWIND STREQUAL available
      OR NOT libstacktrail_unwind_libraries STREQUAL libraries
      OR NOT HAVE_GETIPINFO STREQUAL ipinfo)
    message(FATAL_ERROR "Expected ${available}, '${libraries}', ${ipinfo}. "
      "Got ${LIBSTACKTRAIL_HAVE_UNWIND}, '${libstacktrail_unwind_libraries}', ${HAVE_GETIPINFO}.")
  endif()
endfunction()

check_selection(OFF "" OFF)
set(LIBSTACKTRAIL_UNWIND_CXXABI_PTHREAD ON)
set(LIBSTACKTRAIL_GETIPINFO_CXXABI_PTHREAD ON)
check_selection(ON "c++abi;pthread" ON)
set(LIBSTACKTRAIL_UNWIND_GCC_S ON)
check_selection(ON gcc_s OFF)
set(LIBSTACKTRAIL_GETIPINFO_GCC_S ON)
check_selection(ON gcc_s ON)
set(LIBSTACKTRAIL_UNWIND_DEFAULT ON)
check_selection(ON "" OFF)

# An installed unwindtrail comes first, unless the user wants the compiler's.
set(installed ON)
check_selection(ON unwindtrail::itanium ON)
set(LIBSTACKTRAIL_UNWINDER unwindtrail)
check_selection(ON unwindtrail::itanium ON)
set(LIBSTACKTRAIL_UNWINDER compiler)
check_selection(ON "" OFF)
set(LIBSTACKTRAIL_UNWINDER auto)

# The user wants none, although there is one.
set(LIBSTACKTRAIL_HAVE_UNWIND OFF CACHE BOOL "")
check_selection(OFF "" OFF)
# What a failed check of an older version left behind.
set(installed OFF)
set(LIBSTACKTRAIL_HAVE_UNWIND "" CACHE INTERNAL "")
check_selection(ON "" OFF)
