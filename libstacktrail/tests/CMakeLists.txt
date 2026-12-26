# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

# Functional tests: build in-tree (via add_subdirectory) or standalone against
# an installed libstacktrail:
#   cmake -S libstacktrail/tests -B build/tests -DCMAKE_PREFIX_PATH=<install-prefix>
cmake_minimum_required(VERSION 3.28...4.4)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_CURRENT_BINARY_DIR)
  message(FATAL_ERROR "In-source builds are not supported. Remove CMakeCache.txt "
                      "and CMakeFiles/, then configure with -B <dir> or a preset.")
endif()
project(libstacktrail-tests LANGUAGES C)

if(PROJECT_IS_TOP_LEVEL)
  include(CTest)
endif()
# In-tree the alias already exists; standalone it comes from the package.
if(NOT TARGET stacktrail::stacktrail)
  find_package(libstacktrail 1.0 CONFIG REQUIRED)
endif()

# On macOS, the debug information is read from a dSYM file.
if(APPLE)
  find_program(LIBSTACKTRAIL_DSYMUTIL dsymutil REQUIRED)
endif()

foreach(test IN ITEMS basics)
  add_executable(libstacktrail-tests.${test} ${test}/driver.c)
  target_link_libraries(libstacktrail-tests.${test} PRIVATE stacktrail::stacktrail)
  # The oldest C standard that a program with the public headers may use
  # (decision 0002).
  set_target_properties(libstacktrail-tests.${test} PROPERTIES
    C_STANDARD          99
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS        OFF)
  # The test looks for its own debug information, whatever the build type.
  target_compile_options(libstacktrail-tests.${test} PRIVATE -g)
  if(APPLE)
    add_custom_command(
      TARGET libstacktrail-tests.${test}
      POST_BUILD
      COMMAND ${LIBSTACKTRAIL_DSYMUTIL} $<TARGET_FILE:libstacktrail-tests.${test}>
      VERBATIM)
  endif()
  add_test(NAME libstacktrail-tests.${test} COMMAND libstacktrail-tests.${test})
  # Longer than any of them needs.
  set_tests_properties(libstacktrail-tests.${test} PROPERTIES TIMEOUT 300)
endforeach()
