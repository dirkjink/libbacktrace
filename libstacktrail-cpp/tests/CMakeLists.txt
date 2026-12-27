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
  find_package(libstacktrail-cpp 0.2 CONFIG REQUIRED)
endif()
find_package(Threads REQUIRED)

# The library is not asked: the tests check what it says.
option(LIBSTACKTRAIL_CPP_TESTS_SUPPORTED
  "The tests expect that libstacktrail has an unwinder and reads the programs of this system" ON)

# On macOS, the debug information is read from a dSYM file.
if(APPLE)
  find_program(LIBSTACKTRAIL_CPP_DSYMUTIL dsymutil REQUIRED)
endif()

# libstacktrail_cpp_add_functional_test(<directory> <standard> <name>)
function(libstacktrail_cpp_add_functional_test directory standard name)
  add_executable(${name} ${directory}/driver.cpp)
  target_link_libraries(${name} PRIVATE stacktrail::stacktrail-cpp)
  target_compile_features(${name} PRIVATE cxx_std_${standard})
  set_target_properties(${name} PROPERTIES CXX_EXTENSIONS OFF)
  target_compile_definitions(${name} PRIVATE
    LIBSTACKTRAIL_CPP_TEST_SUPPORTED=$<BOOL:${LIBSTACKTRAIL_CPP_TESTS_SUPPORTED}>)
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
# Programs without exceptions can use the header, too.
foreach(standard IN ITEMS 17 23)
  libstacktrail_cpp_add_functional_test(
    no_exceptions ${standard} libstacktrail-cpp-tests.no_exceptions.cxx${standard})
  target_compile_options(libstacktrail-cpp-tests.no_exceptions.cxx${standard} PRIVATE -fno-exceptions)
endforeach()
option(LIBSTACKTRAIL_CPP_REQUIRE_STD_STACKTRACE
  "Fail if the standard library has no std::stacktrace to compare with" OFF)
# The comparison with std::stacktrace, which not every standard library has.
# With GCC, it is in a library of its own, whose name depends on the version.
if(LIBSTACKTRAIL_CPP_TESTS_SUPPORTED)
  include(CheckCXXSourceCompiles)
  set(libstacktrail_cpp_standard_libraries "")
  foreach(library IN ITEMS stdc++exp stdc++_libbacktrace)
    string(MAKE_C_IDENTIFIER "LIBSTACKTRAIL_CPP_HAS_${library}" has_library)
    block()
      # A project can set an older standard, which the check would use.
      set(CMAKE_CXX_STANDARD 23)
      set(CMAKE_REQUIRED_LIBRARIES ${library})
      check_cxx_source_compiles("
        #include <stacktrace>
        int main() { return static_cast<int>(std::stacktrace::current().at(0).source_line()); }"
        ${has_library})
    endblock()
    if(${has_library})
      set(libstacktrail_cpp_standard_libraries ${library})
      break()
    endif()
  endforeach()
  if(libstacktrail_cpp_standard_libraries)
    libstacktrail_cpp_add_functional_test(standard 23 libstacktrail-cpp-tests.standard)
    target_link_libraries(libstacktrail-cpp-tests.standard PRIVATE ${libstacktrail_cpp_standard_libraries})
  elseif(LIBSTACKTRAIL_CPP_REQUIRE_STD_STACKTRACE)
    message(FATAL_ERROR "libstacktrail-cpp: no std::stacktrace to compare with")
  else()
    message(STATUS "libstacktrail-cpp: no std::stacktrace, the comparison with it is skipped")
  endif()
endif()
libstacktrail_cpp_add_functional_test(threads 17 libstacktrail-cpp-tests.threads)
target_link_libraries(libstacktrail-cpp-tests.threads PRIVATE Threads::Threads)
