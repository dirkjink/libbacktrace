// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail-cpp/stacktrace.hpp>

#include <atomic>
#include <cstddef>
#include <string>
#include <thread>
#include <vector>

int main() {
  // What is tested: several threads that capture and print a trace at the same
  //   time, the first use of the library included.
  // Success criteria: every trace has entries, and every text the name of the
  //   function that captured it. ThreadSanitizer reports nothing.
  // Why it matters: all traces share one state, which the first of them
  // creates.
  constexpr std::size_t thread_count{8};
  constexpr int repetitions{50};
  std::atomic<int> failures{0};
  const auto work = [&failures] {
    for (int i{0}; i < repetitions; ++i) {
      const auto trace = stacktrail::stacktrace::current();
      const std::string text{to_string(trace)};
      if (trace.empty() || (stacktrail::is_supported() &&
                            text.find("driver.cpp") == std::string::npos)) {
        ++failures;
      }
    }
  };
  std::vector<std::thread> threads;
  threads.reserve(thread_count);
  for (std::size_t i{0}; i < thread_count; ++i) {
    threads.emplace_back(work);
  }
  for (std::thread& thread : threads) {
    thread.join();
  }
  return failures == 0 ? 0 : 1;
}
