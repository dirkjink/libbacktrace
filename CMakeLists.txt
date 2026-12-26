# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

# Workspace (superbuild): composes independent packages. The package below
# also builds on its own; nothing here is required by it.
cmake_minimum_required(VERSION 3.28...4.4)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_CURRENT_BINARY_DIR)
  message(FATAL_ERROR "In-source builds are not supported. Remove CMakeCache.txt "
                      "and CMakeFiles/, then use a preset: cmake --preset dev")
endif()
# The workspace version is the release version: the tag vX.Y.Z and
# "version-semver" in vcpkg.json must match it (.github/workflows/release.yml,
# rule REL-2). The package keeps its own version in its project() call. Both
# languages, because the presets set the flags of both; a package enables
# only the ones it uses.
project(stacktrail-workspace VERSION 1.0.0 LANGUAGES C CXX)

include(CTest)

# The package enables its tests by default only when top-level; in the
# workspace we want them.
set(LIBSTACKTRAIL_BUILD_TESTS ON)

add_subdirectory(libstacktrail)
