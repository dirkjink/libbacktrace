# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

# Functional tests: build in-tree (via add_subdirectory) or standalone against
# an installed libstacktrail-cpp:
#   cmake -S libstacktrail-cpp/tests -B build/tests -DCMAKE_PREFIX_PATH=<install-prefix>
cmake_minimum_required(VERSION 3.28...4.4)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_CURRENT_BINARY_DIR)
  message(FATAL_ERROR "In-source builds are not supported. Remove CMakeCache.txt "
                      "and CMakeFiles/, then configure with -B <dir> or a preset.")
endif()
project(libstacktrail-cpp-tests LANGUAGES CXX)

if(PROJECT_IS_TOP_LEVEL)
  include(CTest)
endif()
# In-tree the alias already exists; standalone it comes from the package.
if(NOT TARGET stacktrail::stacktrail-cpp)
  find_package(libstacktrail-cpp 0.1 CONFIG REQUIRED)
endif()
find_package(Threads REQUIRED)

# On macOS, the debug information is read from a dSYM file.
if(APPLE)
  find_program(LIBSTACKTRAIL_CPP_DSYMUTIL dsymutil REQUIRED)
endif()

# libstacktrail_cpp_add_functional_test(<directory> <standard> <name>)
function(libstacktrail_cpp_add_functional_test directory standard name)
  add_executable(${name} ${directory}/driver.cpp)
  target_link_libraries(${name} PRIVATE stacktrail::stacktrail-cpp Threads::Threads)
  set_target_properties(${name} PROPERTIES
    CXX_STANDARD          ${standard}
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS        OFF)
  # The test looks for its own debug information, whatever the build type.
  target_compile_options(${name} PRIVATE -g)
  if(APPLE)
    add_custom_command(
      TARGET ${name}
      POST_BUILD
      COMMAND ${LIBSTACKTRAIL_CPP_DSYMUTIL} $<TARGET_FILE:${name}>
      VERBATIM)
  endif()
  add_test(NAME ${name} COMMAND ${name})
  # Longer than any of them needs.
  set_tests_properties(${name} PROPERTIES TIMEOUT 300)
endfunction()

# The header has more in newer standards: <=> and std::format.
foreach(standard IN ITEMS 17 20 23)
  libstacktrail_cpp_add_functional_test(basics ${standard} libstacktrail-cpp-tests.basics.cxx${standard})
endforeach()
libstacktrail_cpp_add_functional_test(threads 17 libstacktrail-cpp-tests.threads)
