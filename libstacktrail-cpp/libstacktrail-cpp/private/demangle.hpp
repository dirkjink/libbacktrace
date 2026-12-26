// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <cstddef>
#include <string>

#include <cxxabi.h>

namespace stacktrail::details {

// A function like abi::__cxa_demangle().
using demangler = char* (*)(const char* name, char* buffer, std::size_t* length,
                            int* status);

// The readable form of the name of a function as the compiler has written it.
// Any other name, such as that of a C function, is returned unchanged. Throws
// std::bad_alloc if there is not enough memory. Only a test passes another
// `demangle_name`.
[[nodiscard]] std::string demangle(
    const char* name, demangler demangle_name = &abi::__cxa_demangle);

}  // namespace stacktrail::details
