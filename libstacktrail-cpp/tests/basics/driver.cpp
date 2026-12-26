// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// Black-box test: uses only the public API, exactly as a consumer would.
#include <libstacktrail-cpp/stacktrace.hpp>
#include <libstacktrail-cpp/version.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#ifdef __cpp_lib_format
#  include <format>
#endif

namespace app {

struct traces {
  stacktrail::stacktrace whole;
  stacktrail::stacktrace without_first;
  stacktrail::stacktrace two;
};

// The functions of the trace. Something follows each call, so that no call is
// turned into a jump. They are not static: GCC leaves the namespace and the
// parameters of a static function out of the debug information.
// NOLINTBEGIN(misc-use-internal-linkage)
[[gnu::noinline]] traces capture() {
  traces result;
  result.whole = stacktrail::stacktrace::current();
  result.without_first = stacktrail::stacktrace::current(1);
  result.two = stacktrail::stacktrace::current(0, 2);
  asm volatile("");
  return result;
}

[[gnu::always_inline]] inline traces inlined() {
  traces result{capture()};
  asm volatile("");
  return result;
}

constexpr std::uint_least32_t outer_line{__LINE__ + 2};
[[gnu::noinline]] traces outer() {
  traces result{inlined()};
  asm volatile("");
  return result;
}

// NOLINTEND(misc-use-internal-linkage)

}  // namespace app

namespace {

bool check(bool condition, const char* what) {
  if (!condition) {
    (void)std::fputs("failed: ", stderr);
    (void)std::fputs(what, stderr);
    (void)std::fputs("\n", stderr);
  }
  return condition;
}

bool ends_with(std::string_view text, std::string_view end) {
  return text.size() >= end.size() &&
         text.substr(text.size() - end.size()) == end;
}

bool contains(std::string_view text, std::string_view part) {
  return text.find(part) != std::string_view::npos;
}

bool check_lookup(const stacktrail::stacktrace& trace) {
  // What is tested: what an entry says about the functions of this program,
  //   one of them inlined into its caller.
  // Success criteria: the first entry is app::capture() in driver.cpp, with a
  //   line; the second one has the frames app::inlined() and app::outer(), in
  //   this order, the latter with the line of the call.
  // Why it matters: an address can stand for several functions. With the
  //   innermost one alone, app::outer() would be missing from the trace.
  const stacktrail::stacktrace_entry first{trace.at(0)};
  if (!check(contains(first.description(), "app::capture()"),
             "description()") ||
      !check(ends_with(first.source_file(), "driver.cpp") &&
                 first.source_line() > 0,
             "source_file() and source_line()")) {
    return false;
  }
  const std::vector<stacktrail::stacktrace_frame> frames{trace.at(1).frames()};
  return check(frames.size() == 2, "frames(): number") &&
         check(contains(frames[0].description, "app::inlined()") &&
                   contains(frames[1].description, "app::outer()"),
               "frames(): names") &&
         check(frames[1].source_line == app::outer_line &&
                   ends_with(frames[1].source_file, "driver.cpp"),
               "frames(): line") &&
         check(trace.at(1).description() == frames[0].description,
               "description() of an inlined function");
}

bool check_text(const stacktrail::stacktrace& trace) {
  // What is tested: to_string() and operator<< for a trace and an entry.
  // Success criteria: the first line is "    #0 0x… in app::capture() …"; the
  //   inlined function and its caller have the lines #1 and #2; both ways give
  //   the same text.
  // Why it matters: it is the format of stacktrail_print() and the sanitizers,
  //   which other programs read.
  const std::string text{to_string(trace)};
  std::ostringstream stream;
  stream << trace;
  std::ostringstream entry_stream;
  entry_stream << trace.at(0);
  const std::size_t second{text.find("\n    #1 0x")};
  const std::size_t third{text.find("\n    #2 0x")};
  return check(stream.str() == text, "operator<< of a trace") &&
         check(entry_stream.str() == to_string(trace.at(0)),
               "operator<< of an entry") &&
         check(text.find("    #0 " + to_string(trace.at(0)) + '\n') ==
                   std::size_t{0},
               "first line") &&
         check(second != std::string::npos && third != std::string::npos,
               "numbers") &&
         check(contains(text.substr(second, third - second), "app::inlined()"),
               "line of the inlined function") &&
         check(contains(text.substr(third), "app::outer()"),
               "line of its caller");
}

bool check_module(const stacktrail::stacktrace& trace) {
  // What is tested: find_module() for a function of this program.
  // Success criteria: the path names this test, and the address is not 0.
  // Why it matters: programs without debug information save this to look the
  //   function up later.
  const std::optional<stacktrail::module_address> found{
      trace.at(0).find_module()};
  return check(found.has_value() &&
                   contains(found->path, "libstacktrail-cpp-tests.basics") &&
                   found->address != 0,
               "find_module()");
}

bool check_new_standards(const stacktrail::stacktrace& trace) {
  // What is tested: <=> and std::format, where the standard library has them.
  // Success criteria: a trace is equal to itself, and greater than an empty
  // one;
  //   an entry is padded like a string; a trace has the text of to_string().
  // Why it matters: these parts of the header are compiled only here.
#ifdef __cpp_lib_three_way_comparison
  if (!check((trace <=> trace) == 0 &&
                 (trace <=> stacktrail::stacktrace{}) > 0 &&
                 (trace.at(0) <=> trace.at(0)) == 0,
             "<=>")) {
    return false;
  }
#endif
#ifdef __cpp_lib_format
  if (!check(std::format("{}", trace) == to_string(trace) &&
                 std::format("{:>8}", stacktrail::stacktrace_entry{}) ==
                     "     ???",
             "std::format")) {
    return false;
  }
#endif
  return !trace.empty();
}

}  // namespace

int main() {
  // What is tested: the depth of the traces, and the version header.
  // Success criteria: a trace begins with the function that calls current(),
  // also
  //   in an optimized program; skip leaves out the first entry, and max_depth
  //   limits the number; the version string has the three numbers.
  // Why it matters: one frame too many shows a function of the library, one too
  //   few hides the function that the trace is about.
  const app::traces traces{app::outer()};
  const stacktrail::stacktrace& whole{traces.whole};
  if (!check(whole.size() >= 3 && traces.two.size() == 2 &&
                 traces.without_first.size() + 1 == whole.size(),
             "number of entries") ||
      !check(std::equal(std::next(whole.begin()), whole.end(),
                        traces.without_first.begin()),
             "skip") ||
      !check(traces.two.at(1) == whole.at(1), "max_depth") ||
      !check(std::to_string(LIBSTACKTRAIL_CPP_VERSION_MAJOR) + "." +
                     std::to_string(LIBSTACKTRAIL_CPP_VERSION_MINOR) + "." +
                     std::to_string(LIBSTACKTRAIL_CPP_VERSION_PATCH) ==
                 LIBSTACKTRAIL_CPP_VERSION_STR,
             "version")) {
    return 1;
  }
  if (!stacktrail::is_supported()) {
    return 0;
  }
  const bool passed{check_lookup(whole) && check_text(whole) &&
                    check_module(whole) && check_new_standards(whole)};
  if (!passed) {
    (void)std::fputs(to_string(whole).c_str(), stderr);
  }
  return passed ? 0 : 1;
}
