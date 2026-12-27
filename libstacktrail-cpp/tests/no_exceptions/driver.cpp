// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// Compiled with -fno-exceptions.
#include <libstacktrail-cpp/stacktrace.hpp>

#include <cstdio>
#include <string>

#ifdef __cpp_lib_format
#  include <format>
#endif

int main() {
  // What is tested: capturing and printing a trace in a program without
  //   exceptions, with std::format where the standard library has it.
  // Success criteria: the program compiles, and the text of the trace names
  // this
  //   file.
  // Why it matters: many programs are compiled like this, and the header has
  //   code of its own for them.
  const auto trace = stacktrail::stacktrace::current();
  const std::string text{to_string(trace)};
#ifdef __cpp_lib_format
  if (std::format("{}", trace) != text ||
      std::format("{:>5}", stacktrail::stacktrace_entry{}) != "  ???") {
    static_cast<void>(std::fputs("failed: std::format\n", stderr));
    return 1;
  }
#endif
  if (LIBSTACKTRAIL_CPP_TEST_SUPPORTED != 0 &&
      text.find("driver.cpp:") == std::string::npos) {
    static_cast<void>(std::fputs("failed: text of the trace\n", stderr));
    static_cast<void>(std::fputs(text.c_str(), stderr));
    return 1;
  }
  return 0;
}
