// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail-cpp/private/demangle.hpp>

#include <cstdlib>
#include <memory>
#include <string>
#include <string_view>

#include <cxxabi.h>

namespace stacktrail::details {

namespace {

struct free_deleter {
  void operator()(char* text) const noexcept {
    // __cxa_demangle() allocates with malloc().
    // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
    std::free(text);
  }
};

}  // namespace

std::string demangle(const char* name) {
  // Without this check, __cxa_demangle() takes the name for that of a type: a C
  // function f() would be shown as "float".
  if (std::string_view{name}.substr(0, 2) != "_Z") {
    return name;
  }
  int status{0};
  const std::unique_ptr<char, free_deleter> readable{
      abi::__cxa_demangle(name, nullptr, nullptr, &status)};
  return status == 0 && readable != nullptr ? readable.get() : name;
}

}  // namespace stacktrail::details
