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
  return shared.failures == 0 ? 0 : 1;
}
