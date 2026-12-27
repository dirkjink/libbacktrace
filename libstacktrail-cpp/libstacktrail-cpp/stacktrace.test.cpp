// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail-cpp/stacktrace.hpp>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <utility>

#ifdef __cpp_lib_memory_resource
#  include <memory_resource>
#endif

namespace {

// Shared with functions that get no argument for it.
// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables)
// Whether the global operator new fails.
std::atomic<bool> out_of_memory{false};

// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)

// The error handler; `data` is the number of its calls.
void count_error(void* data, [[maybe_unused]] const char* message,
                 [[maybe_unused]] int error_number) noexcept {
  ++*static_cast<int*>(data);
}

// An allocator with an identity, which can be told to fail.
template <typename T>
struct test_allocator {
  using value_type = T;

  int id{0};
  // Requests for more entries fail.
  std::size_t most{std::numeric_limits<std::size_t>::max() / sizeof(T)};

  [[nodiscard]] std::size_t max_size() const noexcept { return most; }

  T* allocate(std::size_t count) {
    if (count > most) {
      throw std::bad_alloc{};
    }
    return std::allocator<T>{}.allocate(count);
  }
  void deallocate(T* memory, std::size_t count) noexcept {
    std::allocator<T>{}.deallocate(memory, count);
  }
  friend bool operator==(const test_allocator& left,
                         const test_allocator& right) noexcept {
    return left.id == right.id;
  }
  friend bool operator!=(const test_allocator& left,
                         const test_allocator& right) noexcept {
    return !(left == right);
  }
};

using test_trace =
    stacktrail::basic_stacktrace<test_allocator<stacktrail::stacktrace_entry>>;

bool check(bool condition, const char* what) {
  if (!condition) {
    static_cast<void>(std::fputs("failed: ", stderr));
    static_cast<void>(std::fputs(what, stderr));
    static_cast<void>(std::fputs("\n", stderr));
  }
  return condition;
}

bool check_entry() {
  // What is tested: stacktrace_entry without a lookup: an empty one, one from
  //   an address, the comparisons and the hash value.
  // Success criteria: only the empty entry converts to false, and looking it up
  //   gives nothing; the order is that of the addresses; equal entries have the
  //   same hash value.
  // Why it matters: programs keep entries in sorted and hashed containers, and
  //   an empty one must not be taken for a function.
  using stacktrail::stacktrace_entry;
  const stacktrace_entry empty;
  const stacktrace_entry low{stacktrace_entry::from_native_handle(1)};
  const stacktrace_entry high{stacktrace_entry::from_native_handle(2)};
  const std::hash<stacktrace_entry> hash;
  return check(!empty && low && low.native_handle() == 1, "entry: bool") &&
         check(empty.description().empty() && empty.source_file().empty() &&
                   empty.source_line() == 0 && empty.frames().empty() &&
                   !empty.find_module() && to_string(empty) == "???",
               "entry: empty") &&
         check(low == low && low != high && low < high && high > low &&
                   low <= high && high >= low,
               "entry: comparison") &&
         check(hash(low) == hash(stacktrace_entry::from_native_handle(1)),
               "entry: hash");
}

bool check_unknown_address() {
  // What is tested: the lookups for an address where no module is.
  // Success criteria: to_string() is "0x10 in ???", and find_module() returns
  //   nothing.
  // Why it matters: a damaged stack or generated code leads to such addresses,
  //   and the trace must still show them.
  const auto entry = stacktrail::stacktrace_entry::from_native_handle(0x10);
  return check(to_string(entry) == "0x10 in ???", "unknown: text") &&
         check(!entry.find_module(), "unknown: module");
}

bool check_container() {
  // What is tested: basic_stacktrace as a container, with an allocator that has
  //   an identity.
  // Success criteria: the iterators, size(), at() and operator[] agree; at()
  //   throws behind the end; copies are equal, use the given allocator and have
  //   the same hash value; swap() exchanges; the shorter trace is less.
  // Why it matters: it is the interface of std::stacktrace, on which programs
  //   that move over depend.
  const test_allocator<stacktrail::stacktrace_entry> first{1};
  const test_allocator<stacktrail::stacktrace_entry> second{2};
  const test_trace trace{test_trace::current(first)};
  if (!check(trace.size() >= 2 && !trace.empty() &&
                 trace.size() <= trace.max_size(),
             "container: size") ||
      !check(trace.end() - trace.begin() ==
                 static_cast<test_trace::difference_type>(trace.size()),
             "container: iterators") ||
      !check(
          *trace.begin() == trace[0] && trace.at(0) == trace[0] &&
              *trace.rbegin() == trace[trace.size() - 1] &&
              trace.crend() - trace.crbegin() == trace.cend() - trace.cbegin(),
          "container: elements")) {
    return false;
  }
  try {
    static_cast<void>(trace.at(trace.size()));
    return check(false, "container: at");
  } catch (const std::out_of_range&) {
    // As expected.
    static_cast<void>(trace);
  }
  test_trace copy{trace, second};
  test_trace shorter{test_trace::current(0, 1, second)};
  const std::hash<test_trace> hash;
  if (!check(copy == trace && copy.get_allocator().id == 2 &&
                 hash(copy) == hash(trace),
             "container: copy") ||
      !check(shorter.size() == 1 && shorter < copy && shorter != copy &&
                 copy > shorter && shorter <= copy && copy >= shorter,
             "container: comparison")) {
    return false;
  }
  swap(copy, shorter);
  const test_trace moved{std::move(shorter), first};
  return check(copy.size() == 1 && moved == trace, "container: swap and move");
}

bool check_out_of_memory() {
  // What is tested: a capture whose allocator fails at once, and a lookup while
  //   the global operator new fails, which throws inside a callback of the C
  //   library.
  // Success criteria: current() returns an empty trace; the lookup throws
  //   std::bad_alloc, and works again afterwards.
  // Why it matters: current() is noexcept, and traces are captured after
  //   errors, the lack of memory included. An exception must not pass through C
  //   code.
  const test_trace failed{test_trace::current({1, 0})};
  if (!check(failed.empty(), "memory: capture")) {
    return false;
  }
  const stacktrail::stacktrace trace{stacktrail::stacktrace::current()};
  const std::string before{to_string(trace)};
  if (!stacktrail::is_supported()) {
    return true;
  }
  bool thrown{false};
  out_of_memory = true;
  try {
    static_cast<void>(trace.at(0).frames());
  } catch (const std::bad_alloc&) {
    thrown = true;
  }
  out_of_memory = false;
  return check(thrown, "memory: lookup") &&
         check(to_string(trace) == before, "memory: afterwards");
}

// Calls itself until the stack has `depth` more functions, and then checks
// traces that need more entries than their allocator has.
// NOLINTNEXTLINE(misc-no-recursion)
[[gnu::noinline]] bool check_growth_at_depth(int depth) {
  if (depth > 0) {
    const bool passed{check_growth_at_depth(depth - 1)};
    asm("");
    return passed;
  }
  // The first block has room for 32 entries.
  constexpr std::size_t first_block{32};
  constexpr std::size_t small{4};
  const test_allocator<stacktrail::stacktrace_entry> one_block{1, first_block};
  const test_allocator<stacktrail::stacktrace_entry> few{1, small};
  return check(stacktrail::stacktrace::current().size() > first_block + 1,
               "growth: depth of the stack") &&
         check(test_trace::current(one_block).empty(), "growth: current()") &&
         check(test_trace::current(1, one_block).empty(), "growth: skip") &&
         check(test_trace::current(0, first_block + 1, one_block).empty(),
               "growth: max_depth") &&
         check(test_trace::current(0, first_block, one_block).size() ==
                   first_block,
               "growth: a full block") &&
         check(test_trace::current(0, small, few).size() == small,
               "growth: a small allocator");
}

bool check_growth() {
  // What is tested: a deep stack with an allocator that gives the first block
  //   of memory but no larger one, for each overload of current(); and one with
  //   less room than current() asks for at first.
  // Success criteria: a trace that does not fit is empty and not cut off; one
  //   that fits has all its entries.
  // Why it matters: a trace that lacks the outer calls looks complete, and
  //   leads to the wrong place.
  constexpr int depth{40};
  return check_growth_at_depth(depth);
}

#ifdef __cpp_lib_memory_resource
bool check_memory_resource() {
  // What is tested: stacktrail::pmr::stacktrace with a memory resource on the
  //   stack.
  // Success criteria: the entries lie in the buffer of the resource; without
  //   room in it, the trace is empty.
  // Why it matters: the type exists in std::pmr, and a program that moves over
  //   can use it.
  constexpr std::size_t size{4096};
  std::array<std::byte, size> buffer{};
  std::pmr::monotonic_buffer_resource resource{
      buffer.data(), buffer.size(), std::pmr::null_memory_resource()};
  const auto trace = stacktrail::pmr::stacktrace::current(0, 2, &resource);
  const auto none =
      stacktrail::pmr::stacktrace::current(std::pmr::null_memory_resource());
  if (!check(trace.size() == 2 && none.empty(), "pmr: size")) {
    return false;
  }
  const std::less<> less;
  const void* const first{&trace[0]};
  const void* const start{buffer.data()};
  const void* const last{&buffer.back()};
  return check(!less(first, start) && less(first, last), "pmr: memory");
}
#endif

bool check_error_handler() {
  // What is tested: set_error_handler() with a skip that leaves out more than
  //   the whole stack.
  // Success criteria: the trace is empty, also for the largest number; the
  //   handler is called with its pointer, and not any more after it was
  //   removed; the function returns the previous handler with its pointer.
  // Why it matters: a wrong number must not lead to an overflow of the int that
  //   the C library takes. Code that sets a handler for a while must be able to
  //   restore the one before.
  int errors{0};
  const stacktrail::error_handler_registration first{
      stacktrail::set_error_handler(&count_error, &errors)};
  const bool set{first.handler == nullptr && first.data == nullptr};
  const bool empty{
      stacktrail::stacktrace::current(1000000).empty() &&
      stacktrail::stacktrace::current(static_cast<std::size_t>(-1)).empty() &&
      stacktrail::stacktrace::current(0, 0).empty()};
  const stacktrail::error_handler_registration second{
      stacktrail::set_error_handler(nullptr)};
  const bool restored{second.handler == &count_error && second.data == &errors};
  const int count{errors};
  static_cast<void>(stacktrail::stacktrace::current(1000000));
  return check(set && restored, "handler: previous") &&
         check(count > 0 && errors == count, "handler: calls") &&
         check(empty, "skip: everything");
}

}  // namespace

// The replacements for the whole test program.
// NOLINTBEGIN(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
void* operator new(std::size_t size) {
  if (!out_of_memory) {
    if (void* const memory{std::malloc(size)}; memory != nullptr) {
      return memory;
    }
  }
  throw std::bad_alloc{};
}
void operator delete(void* memory) noexcept { std::free(memory); }
void operator delete(void* memory, [[maybe_unused]] std::size_t size) noexcept {
  std::free(memory);
}
// NOLINTEND(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)

int main() {
  // What is tested: entries and traces without the names of functions:
  //   comparisons, the interface of a container, a lack of memory, and the
  //   error handler. Each function above says more.
  // Success criteria: is_supported() says what the build expects, and every
  //   check holds; the first one that does not is printed. Without an unwinder,
  //   there are no traces to check.
  // Why it matters: programs keep traces in containers and capture them after
  //   errors, when memory may be missing too.
  if (!check(
          stacktrail::is_supported() == (LIBSTACKTRAIL_CPP_TEST_SUPPORTED != 0),
          "is_supported(), see LIBSTACKTRAIL_CPP_TESTS_SUPPORTED") ||
      !check_entry() || !check_unknown_address()) {
    return 1;
  }
  if (!stacktrail::is_supported() &&
      stacktrail::stacktrace::current().empty()) {
    return 0;
  }
  const bool passed{check_container() && check_out_of_memory() &&
                    check_growth() &&
#ifdef __cpp_lib_memory_resource
                    check_memory_resource() &&
#endif
                    check_error_handler()};
  return passed ? 0 : 1;
}
