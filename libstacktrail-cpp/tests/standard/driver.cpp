// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// Uses std::stacktrace and this library in the same way and compares them. It
// is built only where the standard library has std::stacktrace.
#include <libstacktrail-cpp/stacktrace.hpp>

#include <algorithm>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <format>
#include <functional>
#include <iterator>
#include <memory>
#include <memory_resource>
#include <ranges>
#include <sstream>
#include <stacktrace>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace app {

// The same names in both libraries.
struct standard_library {
  using entry = std::stacktrace_entry;
  using trace = std::stacktrace;
  using pmr_trace = std::pmr::stacktrace;
  template <typename Allocator>
  using basic_trace = std::basic_stacktrace<Allocator>;
};
struct this_library {
  using entry = stacktrail::stacktrace_entry;
  using trace = stacktrail::stacktrace;
  using pmr_trace = stacktrail::pmr::stacktrace;
  template <typename Allocator>
  using basic_trace = stacktrail::basic_stacktrace<Allocator>;
};

struct traces {
  std::stacktrace expected;
  stacktrail::stacktrace actual;
};

// The functions of the traces. They are not static, and something follows each
// call, as in the test "basics".
// NOLINTBEGIN(misc-use-internal-linkage)
[[gnu::noinline]] traces capture() {
  traces result{.expected = std::stacktrace::current(),
                .actual = stacktrail::stacktrace::current()};
  asm("");
  return result;
}

[[gnu::always_inline]] inline traces inlined() {
  traces result{capture()};
  asm("");
  return result;
}

[[gnu::noinline]] traces outer() {
  traces result{inlined()};
  asm("");
  return result;
}
// NOLINTEND(misc-use-internal-linkage)

}  // namespace app

namespace {

bool check(bool condition, const std::string& what) {
  if (!condition) {
    static_cast<void>(std::fputs(("failed: " + what + "\n").c_str(), stderr));
  }
  return condition;
}

template <typename Trace>
concept has_all_types = requires {
  typename Trace::value_type;
  typename Trace::const_reference;
  typename Trace::reference;
  typename Trace::const_iterator;
  typename Trace::iterator;
  typename Trace::const_reverse_iterator;
  typename Trace::reverse_iterator;
  typename Trace::difference_type;
  typename Trace::size_type;
  typename Trace::allocator_type;
};

// The C++ standard says that the entries cannot be changed. In GCC, they can
// be, through an iterator, so this is not compared.
static_assert(
    std::same_as<std::iter_reference_t<stacktrail::stacktrace::iterator>,
                 const stacktrail::stacktrace_entry&>);

// What the compiler says about the types of a library, a line for each fact.
template <typename Library>
std::string describe_types() {
  using entry = typename Library::entry;
  using trace = typename Library::trace;
  using pmr_trace = typename Library::pmr_trace;
  std::ostringstream text;
  text << "entry is regular: " << std::regular<entry> << '\n'
       << "entry has a strong order: "
       << std::three_way_comparable<entry, std::strong_ordering> << '\n'
       << "entry is trivially copyable: "
       << std::is_trivially_copyable_v<entry> << '\n'
       << "entry converts to bool by itself: "
       << std::is_convertible_v<entry, bool> << '\n'
       << "address is a uintptr_t: "
       << std::same_as<typename entry::native_handle_type,
                       std::uintptr_t> << '\n'
       << "trace has all types: " << has_all_types<trace> << '\n'
       << "trace has the default allocator: "
       << std::same_as<trace, typename Library::template basic_trace<
                                  std::allocator<entry>>> << '\n'
       << "pmr trace has a polymorphic allocator: "
       << std::same_as<pmr_trace,
                       typename Library::template basic_trace<
                           std::pmr::polymorphic_allocator<entry>>> << '\n'
       << "trace is regular: " << std::regular<trace> << '\n'
       << "trace has a strong order: "
       << std::three_way_comparable<trace, std::strong_ordering> << '\n'
       << "trace has random access: "
       << std::ranges::random_access_range<const trace> << '\n'
       << "allocator converts to a trace by itself: "
       << std::is_convertible_v<std::allocator<entry>, trace> << '\n'
       << "trace moves without exceptions: "
       << std::is_nothrow_move_constructible_v<trace> << '\n'
       << "current() has no exceptions: "
       << (noexcept(trace::current()) && noexcept(trace::current(1)) &&
           noexcept(trace::current(1, 1)))
       << '\n';
  return text.str();
}

// What a library does, a line for each fact.
template <typename Library>
std::string describe_behavior() {
  using entry = typename Library::entry;
  using trace = typename Library::trace;
  using pmr_trace = typename Library::pmr_trace;
  const std::allocator<entry> allocator;
  const trace whole{trace::current(allocator)};
  const trace shorter{trace::current(1, allocator)};
  const trace first{trace::current(0, 1, allocator)};
  const trace none{allocator};
  const pmr_trace other{pmr_trace::current()};
  trace copy{whole, allocator};
  trace target{first};
  const std::hash<trace> hash;
  const std::hash<entry> entry_hash;
  std::ostringstream text;
  text << "skip: " << whole.size() - shorter.size() << '\n'
       << "largest depth: " << first.size() << trace::current(0, 0).size()
       << '\n'
       << "empty trace: " << none.empty() << none.size() << to_string(none)
       << '\n'
       << "copy: " << (copy == whole) << (hash(copy) == hash(whole)) << '\n'
       << "order: " << (none < first) << (first < whole) << (whole > first)
       << (whole != first) << ((whole <=> copy) == 0) << '\n'
       << "other allocator: " << (whole == other) << (other.size() > 1) << '\n'
       << "iterators: " << (*whole.begin() == whole[0])
       << (*whole.rbegin() == whole[whole.size() - 1])
       << (whole.cend() - whole.cbegin() ==
           static_cast<std::ptrdiff_t>(whole.size()))
       << (whole.crend() - whole.crbegin() == whole.rend() - whole.rbegin())
       << '\n'
       << "largest size: " << (whole.max_size() >= whole.size()) << '\n'
       << "empty entry: " << static_cast<bool>(entry{}) << entry{}.description()
       << entry{}.source_file() << entry{}.source_line() << '\n'
       << "entry: " << static_cast<bool>(whole[0]) << (whole[0] == copy.at(0))
       << (entry_hash(whole[0]) == entry_hash(copy[0])) << '\n';
  swap(copy, target);
  target.swap(copy);
  swap(copy, target);
  text << "swap: " << copy.size() << (target == whole) << '\n';
  std::ostringstream stream;
  stream << whole[0] << whole;
  text << "stream: " << (stream.str() == to_string(whole[0]) + to_string(whole))
       << '\n';
  try {
    static_cast<void>(whole.at(whole.size()));
    text << "at() behind the end: nothing\n";
  } catch (const std::out_of_range&) {
    text << "at() behind the end: std::out_of_range\n";
  }
  return text.str();
}

// Which formats std::format takes for an entry and for a trace.
template <typename Library>
std::string describe_formats() {
  std::ostringstream text;
  const auto takes = [&text](std::string_view format, const auto& value) {
    const int width{100};
    try {
      static_cast<void>(
          std::vformat(format, std::make_format_args(value, width)));
      text << format << ": yes\n";
    } catch (const std::format_error&) {
      text << format << ": no\n";
    }
  };
  const auto trace = Library::trace::current(0, 1);
  for (const std::string_view format :
       {"{0:}", "{0:100}", "{0:<100}", "{0:*^100}", "{0:>{1}}", "{0:.5}",
        "{0:100.5}", "{0:s}", "{0:>100s}", "{0:?}", "{0:d}"}) {
    takes(format, trace[0]);
    takes(format, trace);
  }
  return text.str();
}

bool check_same(const std::string& expected, const std::string& actual,
                const std::string& what) {
  return check(expected == actual, what + "\nstd::stacktrace:\n" + expected +
                                       "libstacktrail-cpp:\n" + actual);
}

bool check_addresses(const app::traces& traces) {
  // What is tested: the traces that both libraries capture in one function.
  // Success criteria: apart from the first entry, which is another call in the
  //   same function, all addresses are the same. GCC can have an empty entry at
  //   the end, for the end marker of the stack, which this library leaves out.
  // Why it matters: one frame more or less would show another caller.
  std::vector<std::uintptr_t> expected;
  for (const std::stacktrace_entry& entry : traces.expected) {
    if (entry) {
      expected.push_back(entry.native_handle());
    }
  }
  std::vector<std::uintptr_t> actual;
  for (const stacktrail::stacktrace_entry& entry : traces.actual) {
    actual.push_back(entry.native_handle());
  }
  return check(expected.size() > 2 && expected.size() == actual.size(),
               "number of entries: " + std::to_string(expected.size()) +
                   " and " + std::to_string(actual.size())) &&
         check(std::equal(std::next(expected.begin()), expected.end(),
                          std::next(actual.begin())),
               "addresses");
}

// Whether both libraries found the same file. One of them can put the directory
// of the build before the path and the other one not: with paths that the
// compiler was told to shorten, and in programs from Clang.
bool is_same_file(const std::string& expected, const std::string& actual) {
  return !expected.empty() && !actual.empty() &&
         (expected.ends_with(actual) || actual.ends_with(expected));
}

bool check_lookups(const std::stacktrace& trace) {
  // What is tested: what both libraries say about the same addresses, from the
  //   function that captured the trace to main(). One of the functions is
  //   inlined.
  // Success criteria: description() and source_line() are the same, and
  //   source_file() too, apart from the directory of the build; main() is
  //   found.
  // Why it matters: it is what a program shows to its users.
  for (const std::stacktrace_entry& expected : trace) {
    const auto actual = stacktrail::stacktrace_entry::from_native_handle(
        expected.native_handle());
    if (!check(expected.description() == actual.description() &&
                   is_same_file(expected.source_file(), actual.source_file()) &&
                   expected.source_line() == actual.source_line(),
               "lookup\nstd::stacktrace: " + std::to_string(expected) +
                   "\nlibstacktrail-cpp: " + to_string(actual))) {
      return false;
    }
    if (expected.description() == "main") {
      return true;
    }
  }
  return check(false, "main() is not in the trace");
}

}  // namespace

int main() {
  // What is tested: this library beside std::stacktrace, with the same source
  //   code for both: the properties of the types, what the functions do, the
  //   formats of std::format, the captured addresses and the lookups.
  // Success criteria: both give the same results; the first difference is
  //   printed with both of them. The text of a trace is not compared, because
  //   the C++ standard leaves it open.
  // Why it matters: a program moves over from std::stacktrace, or back to it,
  //   by changing the header and the namespace.
  using app::standard_library;
  using app::this_library;
  if (!check_same(describe_types<standard_library>(),
                  describe_types<this_library>(), "types") ||
      !check_same(describe_behavior<standard_library>(),
                  describe_behavior<this_library>(), "behavior")) {
    return 1;
  }
  // GCC 13 cannot format its stack traces yet.
  if constexpr (std::default_initializable<
                    std::formatter<std::stacktrace_entry>>) {
    if (!check_same(describe_formats<standard_library>(),
                    describe_formats<this_library>(), "formats")) {
      return 1;
    }
  }
  const app::traces traces{app::outer()};
  return check_addresses(traces) && check_lookups(traces.expected) ? 0 : 1;
}
