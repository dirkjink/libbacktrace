// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail-cpp/private/demangle.hpp>

#include <cstdlib>
#include <memory>
#include <new>
#include <string>
#include <string_view>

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

std::string demangle(const char* name, demangler demangle_name) {
  // Without this check, __cxa_demangle() takes the name for that of a type: a C
  // function f() would be shown as "float".
  if (std::string_view{name}.substr(0, 2) != "_Z") {
    return name;
  }
  constexpr int no_memory{-1};
  int status{0};
  const std::unique_ptr<char, free_deleter> readable{
      demangle_name(name, nullptr, nullptr, &status)};
  if (status == no_memory) {
    throw std::bad_alloc{};
  }
  return status == 0 && readable != nullptr ? readable.get() : name;
}

}  // namespace stacktrail::details
