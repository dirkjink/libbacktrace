// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <string>

namespace stacktrail::details {

// The readable form of the name of a function as the compiler has written it.
// Any other name, such as that of a C function, is returned unchanged.
[[nodiscard]] std::string demangle(const char* name);

}  // namespace stacktrail::details
