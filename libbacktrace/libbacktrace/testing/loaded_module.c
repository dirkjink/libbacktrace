// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// A shared library that pecoff/pecoff_dll.test.c loads: a function that is
// not in the program.

__attribute__((dllexport)) int loaded_module_function(int value) {
  return value + 1;
}
