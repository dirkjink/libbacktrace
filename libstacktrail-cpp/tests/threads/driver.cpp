// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail-cpp/stacktrace.hpp>

#include <atomic>
#include <cstddef>
#include <functional>
#include <string>
#include <thread>
#include <vector>

namespace app {

// What the threads share.
struct work {
  std::atomic<bool> has_started{false};
  std::atomic<int> failures{0};
};

// Not static: GCC leaves the namespace of a static function out of the debug
// information.
// NOLINTNEXTLINE(misc-use-internal-linkage)
[[gnu::noinline]] void capture_and_print(work& shared) {
  constexpr int repetitions{50};
  while (!shared.has_started) {
    std::this_thread::yield();
  }
  for (int i{0}; i < repetitions; ++i) {
    const auto trace = stacktrail::stacktrace::current();
    if (trace.empty()) {
      if (LIBSTACKTRAIL_CPP_TEST_SUPPORTED != 0) {
        ++shared.failures;
      }
      continue;
    }
    const std::string text{to_string(trace)};
    const std::string first{text.substr(0, text.find('\n'))};
    if (LIBSTACKTRAIL_CPP_TEST_SUPPORTED != 0 &&
        (first.find(" in app::capture_and_print(") == std::string::npos ||
         first.find("driver.cpp:") == std::string::npos)) {
      ++shared.failures;
    }
  }
}

}  // namespace app

namespace {

// What an error handler belongs to, and what it has seen.
struct receiver {
  int number;
  std::atomic<int> calls{0};
  std::atomic<int> mistakes{0};
};

// The error handler of the receiver with this number.
template <int number>
void on_error(void* data, [[maybe_unused]] const char* message,
              [[maybe_unused]] int error_number) noexcept {
  auto& target = *static_cast<receiver*>(data);
  ++target.calls;
  if (target.number != number) {
    ++target.mistakes;
  }
}

bool check_error_handler() {
  // What is tested: an error handler that is replaced again and again, together
  //   with its pointer, while other threads cause errors.
  // Success criteria: there are errors, and each handler only ever gets its own
  //   pointer. ThreadSanitizer reports nothing.
  // Why it matters: a handler that gets the pointer of another one treats it as
  //   the wrong type and can crash the program.
  constexpr std::size_t thread_count{4};
  constexpr int repetitions{2000};
  // More than any stack has, which is an error.
  constexpr std::size_t too_many{1000000};
  receiver first{1};
  receiver second{2};
  static_cast<void>(stacktrail::set_error_handler(&on_error<1>, &first));
  std::atomic<std::size_t> running{thread_count};
  std::vector<std::thread> threads;
  threads.reserve(thread_count);
  for (std::size_t i{0}; i < thread_count; ++i) {
    threads.emplace_back([&running] {
      for (int j{0}; j < repetitions; ++j) {
        static_cast<void>(stacktrail::stacktrace::current(too_many));
      }
      --running;
    });
  }
  while (running > 0) {
    static_cast<void>(stacktrail::set_error_handler(&on_error<2>, &second));
    static_cast<void>(stacktrail::set_error_handler(&on_error<1>, &first));
  }
  for (std::thread& thread : threads) {
    thread.join();
  }
  static_cast<void>(stacktrail::set_error_handler(nullptr));
  return first.calls + second.calls > 0 && first.mistakes == 0 &&
         second.mistakes == 0;
}

}  // namespace

int main() {
  // What is tested: several threads that capture and print a trace at the same
  //   time, the first use of the library included.
  // Success criteria: every trace has entries, and the first line of every text
  //   the name and the file of the function that captured it. ThreadSanitizer
  //   reports nothing.
  // Why it matters: all traces share one state, which the first of them
  //   creates.
  constexpr std::size_t thread_count{8};
  app::work shared;
  std::vector<std::thread> threads;
  threads.reserve(thread_count);
  for (std::size_t i{0}; i < thread_count; ++i) {
    threads.emplace_back(&app::capture_and_print, std::ref(shared));
  }
  shared.has_started = true;
  for (std::thread& thread : threads) {
    thread.join();
  }
  return shared.failures == 0 && check_error_handler() ? 0 : 1;
}
