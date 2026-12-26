// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail-cpp/private/demangle.hpp>

int main() {
  // What is tested: details::demangle() with the name of a C++ function, of C
  //   functions, and with one that only looks like a C++ name.
  // Success criteria: "_ZN3app3runEi" becomes "app::run(int)"; "main", "f" and
  //   "" stay as they are, and so does "_Zjunk".
  // Why it matters: abi::__cxa_demangle() also accepts the names of types. A C
  //   function f() would appear as "float" in a trace.
  using stacktrail::details::demangle;
  if (demangle("_ZN3app3runEi") != "app::run(int)") {
    return 1;
  }
  if (demangle("main") != "main") {
    return 2;
  }
  if (demangle("f") != "f") {
    return 3;
  }
  if (!demangle("").empty()) {
    return 4;
  }
  if (demangle("_Zjunk") != "_Zjunk") {
    return 5;
  }
  return 0;
}
