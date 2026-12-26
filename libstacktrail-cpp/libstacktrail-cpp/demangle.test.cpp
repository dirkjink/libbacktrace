// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail-cpp/private/demangle.hpp>

#include <cstddef>
#include <new>

namespace {

// abi::__cxa_demangle() without memory.
char* demangle_without_memory([[maybe_unused]] const char* name,
                              [[maybe_unused]] char* buffer,
                              [[maybe_unused]] std::size_t* length,
                              int* status) {
  *status = -1;
  return nullptr;
}

}  // namespace

int main() {
  // What is tested: details::demangle() with the name of a C++ function, of C
  //   functions, and with one that only looks like a C++ name; and without
  //   memory for the demangler.
  // Success criteria: "_ZN3app3runEi" becomes "app::run(int)"; "main", "f" and
  //   "" stay as they are, and so does "_Zjunk"; without memory, the function
  //   throws std::bad_alloc.
  // Why it matters: abi::__cxa_demangle() also accepts the names of types. A C
  //   function f() would appear as "float" in a trace. And a program could not
  //   tell a name that is no C++ name from a lack of memory.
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
  try {
    static_cast<void>(demangle("_ZN3app3runEi", &demangle_without_memory));
    return 6;
  } catch (const std::bad_alloc&) {
    return 0;
  }
}
