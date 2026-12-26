# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

# Added conditionally from the package root (LIBSTACKTRAIL_PLATFORM).
# Contributes sources to the package target only: the target, its file sets
# and all properties are owned by the package root. The tests are in
# cmake/libstacktrail-unit-tests.cmake: they run on every platform.
target_sources(libstacktrail PRIVATE unknown.c)
