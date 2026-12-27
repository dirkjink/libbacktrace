# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

cmake_minimum_required(VERSION 3.28...4.4)

# In-source builds would drop generated headers (export.hpp, version.hpp)
# right next to the real ones. Checked before project() so it fails before
# compiler detection.
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_CURRENT_BINARY_DIR)
  message(FATAL_ERROR "In-source builds are not supported. Remove CMakeCache.txt "
                      "and CMakeFiles/, then configure with -B <dir> or a preset.")
endif()

project(libstacktrail-cpp VERSION 0.2.0
  DESCRIPTION "Stack traces for C++17 with the interface of std::stacktrace"
  LANGUAGES CXX)

# Tests are on by default only when this package is the top-level project;
# a workspace switches them on explicitly.
if(PROJECT_IS_TOP_LEVEL)
  include(CTest)
endif()
option(LIBSTACKTRAIL_CPP_BUILD_TESTS "Build libstacktrail-cpp unit and functional tests" ${PROJECT_IS_TOP_LEVEL})
# In a workspace, LIBSTACKTRAIL_PLATFORM can select the reader for the object
# files of another system. That one cannot read the test programs.
set(libstacktrail_cpp_tests_supported ON)
if(LIBSTACKTRAIL_PLATFORM MATCHES "^(elf|macho|pecoff|unknown)$")
  if(APPLE)
    set(libstacktrail_cpp_native_platform macho)
  elseif(WIN32 OR CYGWIN OR MSYS)
    set(libstacktrail_cpp_native_platform pecoff)
  else()
    set(libstacktrail_cpp_native_platform elf)
  endif()
  if(NOT LIBSTACKTRAIL_PLATFORM STREQUAL libstacktrail_cpp_native_platform)
    set(libstacktrail_cpp_tests_supported OFF)
  endif()
endif()
# In a workspace the C target also knows whether the C linker found an
# unwinder. Keep the explicit expectation for a separately built package.
if(TARGET stacktrail::stacktrail)
  get_target_property(libstacktrail_cpp_unwinder stacktrail::stacktrail LIBSTACKTRAIL_HAS_UNWINDER)
  if(libstacktrail_cpp_unwinder STREQUAL "OFF")
    set(libstacktrail_cpp_tests_supported OFF)
  endif()
endif()
option(LIBSTACKTRAIL_CPP_TESTS_SUPPORTED
  "The tests expect that libstacktrail has an unwinder and reads the programs of this system"
  ${libstacktrail_cpp_tests_supported})
option(LIBSTACKTRAIL_CPP_BUILD_API_DOCS "Add the target libstacktrail-cpp_api_docs (requires Doxygen)" OFF)

include(GenerateExportHeader)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

# --- Dependencies -----------------------------------------------------------------
if(NOT TARGET stacktrail::stacktrail)
  find_package(libstacktrail 1.0 CONFIG REQUIRED)
endif()

# --- Version compatibility ------------------------------------------------------
# Semantic versioning: a new major version may break the API, and so may every
# new minor version while the major version is 0 (CMK-8, CMK-14). The ABI of a
# shared library is not part of the promise (decision 0002).
if(PROJECT_VERSION_MAJOR EQUAL 0)
  set(libstacktrail_cpp_soversion 0.${PROJECT_VERSION_MINOR})
  set(libstacktrail_cpp_compatibility SameMinorVersion)
else()
  set(libstacktrail_cpp_soversion ${PROJECT_VERSION_MAJOR})
  set(libstacktrail_cpp_compatibility SameMajorVersion)
endif()

# --- Library target -----------------------------------------------------------
# libstacktrail-cpp.a / libstacktrail-cpp.so, imported as
# stacktrail::stacktrail-cpp.
add_library(libstacktrail-cpp)
add_library(stacktrail::stacktrail-cpp ALIAS libstacktrail-cpp)
set_target_properties(libstacktrail-cpp PROPERTIES
  OUTPUT_NAME               stacktrail-cpp
  EXPORT_NAME               stacktrail-cpp
  DEBUG_POSTFIX             d
  VERSION                   ${PROJECT_VERSION}
  SOVERSION                 ${libstacktrail_cpp_soversion}
  CXX_VISIBILITY_PRESET     hidden
  VISIBILITY_INLINES_HIDDEN ON)

# Installed as shared libraries, the C library lies beside this one. Windows
# looks there by itself.
if(APPLE)
  set_target_properties(libstacktrail-cpp PROPERTIES INSTALL_RPATH "@loader_path")
elseif(UNIX)
  set_target_properties(libstacktrail-cpp PROPERTIES INSTALL_RPATH "$ORIGIN")
endif()

generate_export_header(libstacktrail-cpp
  BASE_NAME        libstacktrail_cpp
  EXPORT_FILE_NAME ${PROJECT_BINARY_DIR}/libstacktrail-cpp/export.hpp)
configure_file(libstacktrail-cpp/version.hpp.in
  ${PROJECT_BINARY_DIR}/libstacktrail-cpp/version.hpp @ONLY)

target_sources(libstacktrail-cpp
  PRIVATE
    libstacktrail-cpp/demangle.cpp
    libstacktrail-cpp/stacktrace.cpp
  PUBLIC FILE_SET HEADERS
    BASE_DIRS ${PROJECT_SOURCE_DIR}
    FILES
      libstacktrail-cpp/stacktrace.hpp
  PUBLIC FILE_SET generated TYPE HEADERS
    BASE_DIRS ${PROJECT_BINARY_DIR}
    FILES
      ${PROJECT_BINARY_DIR}/libstacktrail-cpp/export.hpp
      ${PROJECT_BINARY_DIR}/libstacktrail-cpp/version.hpp
  PRIVATE FILE_SET private TYPE HEADERS
    BASE_DIRS ${PROJECT_SOURCE_DIR}
    FILES
      libstacktrail-cpp/private/demangle.hpp)

# C++17, not C++20 as in CODE-1: std::stacktrace needs C++23, and this library
# is for the programs that cannot use it (decision 0004).
target_compile_features(libstacktrail-cpp PUBLIC cxx_std_17)
# PRIVATE: no public header includes one of the C library.
target_link_libraries(libstacktrail-cpp PRIVATE stacktrail::stacktrail)
if(NOT BUILD_SHARED_LIBS)
  target_compile_definitions(libstacktrail-cpp PUBLIC LIBSTACKTRAIL_CPP_STATIC_DEFINE)
endif()
# Not a policy but a need of the code: a trace ends at the first function
# without unwind tables, and current() is compiled as part of the program. On
# Apple silicon, Clang leaves the tables out with -fno-exceptions, and every
# trace of the program would be empty.
if(APPLE)
  target_compile_options(libstacktrail-cpp PUBLIC
    $<$<COMPILE_LANGUAGE:C,CXX,OBJC,OBJCXX>:-funwind-tables>)
endif()

# --- Unit tests -------------------------------------------------------------------
# Static configurations only: hidden visibility keeps internals out of a
# shared library.
get_target_property(libstacktrail_cpp_type libstacktrail-cpp TYPE)
if(BUILD_TESTING AND LIBSTACKTRAIL_CPP_BUILD_TESTS AND libstacktrail_cpp_type STREQUAL "STATIC_LIBRARY")
  set(libstacktrail_cpp_unit_tests ON)
else()
  set(libstacktrail_cpp_unit_tests OFF)
endif()

# libstacktrail-cpp/demangle.test.cpp -> target libstacktrail-cpp.demangle.test
function(libstacktrail_cpp_add_unit_test source)
  if(NOT libstacktrail_cpp_unit_tests)
    return()
  endif()
  string(REGEX REPLACE "\\.cpp$" "" test_name "${source}")
  string(REPLACE "/" "." test_name "${test_name}")
  add_executable(${test_name} ${source})
  target_link_libraries(${test_name} PRIVATE libstacktrail-cpp)
  target_compile_definitions(${test_name} PRIVATE
    LIBSTACKTRAIL_CPP_TEST_SUPPORTED=$<BOOL:${LIBSTACKTRAIL_CPP_TESTS_SUPPORTED}>)
  add_test(NAME ${test_name} COMMAND ${test_name})
endfunction()

libstacktrail_cpp_add_unit_test(libstacktrail-cpp/demangle.test.cpp)
libstacktrail_cpp_add_unit_test(libstacktrail-cpp/first_use.test.cpp)
libstacktrail_cpp_add_unit_test(libstacktrail-cpp/stacktrace.test.cpp)
if(libstacktrail_cpp_unit_tests)
  # It includes stacktrace.cpp, which needs the headers of the C library.
  target_link_libraries(libstacktrail-cpp.first_use.test PRIVATE stacktrail::stacktrail)
endif()

# --- API reference ----------------------------------------------------------------
if(LIBSTACKTRAIL_CPP_BUILD_API_DOCS)
  include(cmake/libstacktrail-cpp-api-docs.cmake)
endif()

# --- Installation and package export -------------------------------------------
install(TARGETS libstacktrail-cpp EXPORT libstacktrail-cpp-targets
  FILE_SET HEADERS
  FILE_SET generated)
install(EXPORT libstacktrail-cpp-targets
  NAMESPACE   stacktrail::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libstacktrail-cpp)
configure_package_config_file(cmake/libstacktrail-cpp-config.cmake.in
  ${PROJECT_BINARY_DIR}/libstacktrail-cpp-config.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libstacktrail-cpp)
write_basic_package_version_file(${PROJECT_BINARY_DIR}/libstacktrail-cpp-config-version.cmake
  COMPATIBILITY ${libstacktrail_cpp_compatibility})
install(FILES
    ${PROJECT_BINARY_DIR}/libstacktrail-cpp-config.cmake
    ${PROJECT_BINARY_DIR}/libstacktrail-cpp-config-version.cmake
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libstacktrail-cpp)
install(FILES LICENSE
  DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/libstacktrail-cpp)

# --- Functional tests -------------------------------------------------------------
if(BUILD_TESTING AND LIBSTACKTRAIL_CPP_BUILD_TESTS)
  if(NOT libstacktrail_cpp_unit_tests)
    message(STATUS "libstacktrail-cpp: shared build, unit tests skipped (functional tests still run)")
  endif()
  add_subdirectory(tests)
endif()
