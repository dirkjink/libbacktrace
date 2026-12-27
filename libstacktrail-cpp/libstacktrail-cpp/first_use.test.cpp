// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail-cpp/stacktrace.hpp>

#include <libstacktrail/stacktrail.h>

#include <cerrno>
#include <cstdio>
#include <new>

namespace {

// How many more states cannot be created. Shared with functions that get no
// argument for it.
// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables)
int failures_left{0};
int handler_calls{0};
bool handler_trace_is_empty{false};
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)

// stacktrail_create_state(), first without memory.
stacktrail_state* create_state_or_fail(const char* filename, int flags,
                                       stacktrail_error_callback error_callback,
                                       void* data) {
  if (failures_left > 0) {
    --failures_left;
    error_callback(data, "mmap", ENOMEM);
    return nullptr;
  }
  return stacktrail_create_state(filename, flags, error_callback, data);
}

}  // namespace

// The same code with the function replaced.
// NOLINTNEXTLINE(cppcoreguidelines-macro-usage,readability-identifier-naming)
#define stacktrail_create_state create_state_or_fail
// NOLINTNEXTLINE(bugprone-suspicious-include)
#include <libstacktrail-cpp/stacktrace.cpp>
#undef stacktrail_create_state

namespace {

// Captures a trace for a log, as a program may do.
void on_first_error([[maybe_unused]] void* data,
                    [[maybe_unused]] const char* message,
                    [[maybe_unused]] int error_number) noexcept {
  ++handler_calls;
  if (handler_calls == 1) {
    handler_trace_is_empty = stacktrail::stacktrace::current().empty();
  }
}

bool check(bool condition, const char* what) {
  if (!condition) {
    static_cast<void>(std::fputs("failed: ", stderr));
    static_cast<void>(std::fputs(what, stderr));
    static_cast<void>(std::fputs("\n", stderr));
  }
  return condition;
}

template <typename Lookup>
bool throws_bad_alloc(Lookup lookup) {
  failures_left = 1;
  try {
    lookup();
    return false;
  } catch (const std::bad_alloc&) {
    return true;
  }
}

}  // namespace

int main() {
  // What is tested: the first use of the library in a process, without memory
  //   for the state that all traces share: a capture with an error handler that
  //   captures a trace itself, lookups, and the same with memory again.
  // Success criteria: the captures are empty, and the handler comes back; each
  //   lookup throws std::bad_alloc; an empty entry needs no memory; with
  //   memory, the next capture has entries and the lookup throws nothing.
  // Why it matters: a trace is often captured because something went wrong. A
  //   short lack of memory must neither stop the program nor take away the
  //   traces for the rest of its life.
  const auto entry = stacktrail::stacktrace_entry::from_native_handle(0x10);
  static_cast<void>(stacktrail::set_error_handler(&on_first_error));
  failures_left = 2;
  const bool is_empty{stacktrail::stacktrace::current().empty()};
  static_cast<void>(stacktrail::set_error_handler(nullptr));
  if (!check(is_empty && handler_trace_is_empty && handler_calls == 2,
             "capture without memory") ||
      !check(throws_bad_alloc([entry] { static_cast<void>(entry.frames()); }) &&
                 throws_bad_alloc(
                     [entry] { static_cast<void>(entry.find_module()); }) &&
                 throws_bad_alloc(
                     [entry] { static_cast<void>(to_string(entry)); }),
             "lookup without memory")) {
    return 1;
  }
  failures_left = 1;
  if (!check(
          stacktrail::stacktrace_entry{}.frames().empty() && failures_left == 1,
          "lookup of an empty entry")) {
    return 1;
  }
  failures_left = 0;
  const auto trace = stacktrail::stacktrace::current();
  return check(!stacktrail::is_supported() || !trace.empty(),
               "capture with memory") &&
                 check(to_string(entry) == "0x10 in ???", "lookup with memory")
             ? 0
             : 1;
}
