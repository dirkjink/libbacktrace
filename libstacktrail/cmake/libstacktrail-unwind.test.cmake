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

function(check_selection available libraries ipinfo)
  libstacktrail_find_unwinder()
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

# The user wants none, although there is one.
set(LIBSTACKTRAIL_HAVE_UNWIND OFF CACHE BOOL "")
check_selection(OFF "" OFF)
# What a failed check of an older version left behind.
set(LIBSTACKTRAIL_HAVE_UNWIND "" CACHE INTERNAL "")
check_selection(ON "" OFF)
