# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

# Workspace (superbuild): composes independent packages. Each package below
# also builds on its own; nothing here is required by them.
cmake_minimum_required(VERSION 3.28...4.4)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_CURRENT_BINARY_DIR)
  message(FATAL_ERROR "In-source builds are not supported. Remove CMakeCache.txt "
                      "and CMakeFiles/, then use a preset: cmake --preset dev")
endif()
# The workspace version is the release version: the tag vX.Y.Z and
# "version-semver" in vcpkg.json must match it (.github/workflows/release.yml,
# rule REL-2). The packages keep their own versions in their project() calls. Both
# languages, because the presets set the flags of both; a package enables
# only the ones it uses.
project(stacktrail-workspace VERSION 1.2.0 LANGUAGES C CXX)

include(CTest)

# The packages enable their tests by default only when top-level; in the
# workspace we want them.
set(LIBSTACKTRAIL_BUILD_TESTS ON)
set(LIBSTACKTRAIL_CPP_BUILD_TESTS ON)

# --- Submodules ---------------------------------------------------------------------
# unwindtrail walks the stack (docs/decisions/0005-unwindtrail.md). It needs a
# target that it knows and a compiler with C23; elsewhere libstacktrail uses the
# <unwind.h> of the compiler itself.
set(LIBSTACKTRAIL_UNWINDER "auto" CACHE STRING
  "What walks the stack: auto, unwindtrail or compiler (its <unwind.h>)")
set(stacktrail_add_unwindtrail OFF)
if(LIBSTACKTRAIL_UNWINDER STREQUAL "unwindtrail")
  set(stacktrail_add_unwindtrail ON)
elseif(LIBSTACKTRAIL_UNWINDER STREQUAL "auto"
    AND (LIBSTACKTRAIL_HAVE_UNWIND OR "${LIBSTACKTRAIL_HAVE_UNWIND}" STREQUAL ""))
  set(stacktrail_add_unwindtrail ON)
endif()
if(stacktrail_add_unwindtrail)
  # A warning, not an error: during an update this is intended (DEP-20).
  find_package(Git QUIET)
  if(Git_FOUND AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/.git)
    execute_process(COMMAND ${GIT_EXECUTABLE} submodule status --recursive
                    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
                    OUTPUT_VARIABLE submodule_status ERROR_QUIET)
    if(submodule_status MATCHES "(^|\n)[+U]")
      message(WARNING "A submodule is not at the recorded commit:\n"
                      "${submodule_status}Unless you are updating it, run: "
                      "git submodule update --init --recursive")
    endif()
  endif()
  if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/external/unwindtrail/libunwindtrail/CMakeLists.txt)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/.git)
      message(FATAL_ERROR "Submodule external/unwindtrail is missing. "
                          "Run: git submodule update --init --recursive")
    else()
      message(FATAL_ERROR "external/unwindtrail is empty: this source tree is no git "
                          "checkout but an archive made without submodules. Use a clone, "
                          "the source archive of a release, or -DLIBSTACKTRAIL_UNWINDER=compiler.")
    endif()
  endif()
  if(LIBSTACKTRAIL_UNWINDER STREQUAL "auto")
    # Its own header knows the targets, and is meant for this check. GCC 12
    # accepts -std=c2x, but has neither nullptr nor bool.
    block()
      include(CheckCSourceCompiles)
      set(CMAKE_C_STANDARD 23)
      set(CMAKE_REQUIRED_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/external/unwindtrail/libunwindtrail)
      check_c_source_compiles("
        #include <libunwindtrail/details/platform_config.h>
        static_assert(sizeof(nullptr) == sizeof(void *), \"C23\");
        int main(void) { bool is_ok = true; return is_ok ? 0 : 1; }"
        STACKTRAIL_UNWINDTRAIL_BUILDS)
    endblock()
    if(NOT STACKTRAIL_UNWINDTRAIL_BUILDS)
      set(stacktrail_add_unwindtrail OFF)
      message(STATUS "stacktrail: unwindtrail does not support this target or compiler")
    endif()
  endif()
endif()
if(stacktrail_add_unwindtrail)
  # Outside the build policy (DEP-9). The package, not the workspace of
  # unwindtrail: that one would switch its tests on.
  block()
    set(CMAKE_COMPILE_WARNING_AS_ERROR OFF)
    set(CMAKE_C_CLANG_TIDY "")
    string(APPEND CMAKE_C_FLAGS " -w")
    add_subdirectory(external/unwindtrail/libunwindtrail EXCLUDE_FROM_ALL SYSTEM)
  endblock()
endif()

add_subdirectory(libstacktrail)
add_subdirectory(libstacktrail-cpp)
