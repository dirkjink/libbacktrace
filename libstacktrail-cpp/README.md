# libstacktrail-cpp

Stack traces for C++ programs, with the interface of `std::stacktrace` from C++23. It needs only C++17. The debug
information is read by the C library [libstacktrail](../README.md).

```cpp
#include <libstacktrail-cpp/stacktrace.hpp>

#include <iostream>

void load(int id) {
  std::cerr << "cannot load " << id << '\n' << stacktrail::stacktrace::current();
}

int main() { load(7); }
```

The output, without the last frames, which called `main`:

```text
cannot load 7
    #0 0x5c5227afcebd in load(int) /home/me/app/example.cpp:6
    #1 0x5c5227afcf53 in main /home/me/app/example.cpp:9
```

- **Moving over from `std::stacktrace`:** change the header and the namespace.
- **More than the standard has:** `frames()` also shows the functions that were inlined, and `find_module()` the program
  or shared library of an address.
- **Compilers:** GCC and Clang, not MSVC.
- **Not for signal handlers:** it allocates memory. Use the C library there.
- **Version 0.2:** the interface may still change. The namespace `stacktrail::details` is never part of it.

## Compatibility with std::stacktrace

The library has all classes, functions and operators of the C++23 header `<stacktrace>`, with the same names and
parameters, in the namespace `stacktrail`. What differs:

- **Text:** `to_string()`, `<<` and `std::format()` write the format of the sanitizers, one line for each inlined
  function. The C++ standard leaves the format open, so do not compare the text with that of `std::stacktrace`.
- **Older standards:** `<=>` and `std::format()` need C++20 and a standard library that has them. Before, there are `<`,
  `>`, `<=`, `>=` and `!=`.
- **Separate types:** a `stacktrail::stacktrace` cannot be converted to a `std::stacktrace`, and the macro
  `__cpp_lib_stacktrace` says nothing about this library.
- **Additions:** `frames()`, `find_module()`, `from_native_handle()`, `set_error_handler()` and `is_supported()` do not
  exist in the standard. A program that uses them cannot simply change to `std::stacktrace`.

These tests check it on every change:

| Test | What it shows |
| --- | --- |
| [`standard`](tests/standard/driver.cpp) | The same source code, compiled with `std::stacktrace` and with this library, gives the same types, results, formats, addresses, functions, files and lines. |
| [`stacktrace.test`](libstacktrail-cpp/stacktrace.test.cpp) | Entries and traces compare, hash, copy, swap and use allocators as the standard says, and `current()` returns an empty trace if there is not enough memory. |
| [`basics`](tests/basics/driver.cpp) | In C++17, C++20 and C++23, `current()` begins with its caller and respects `skip` and `max_depth`, the lookups find function, file and line, and `std::format()` takes only the formats of the standard. |
| [`threads`](tests/threads/driver.cpp) | Several threads can capture and print traces at the same time. |

The test `standard` needs a compiler with `std::stacktrace`; in CI, it runs with GCC 13 and 14. It leaves out what
GCC itself does differently: its entries can be changed through an iterator, its traces can end with an empty entry, and
it can put another directory before the path of a file.

## Build and use

Install the C library first, then this one to the same place. In the root directory of the repository:

```sh
cmake -S external/unwindtrail/libunwindtrail -B build/libunwindtrail -DCMAKE_BUILD_TYPE=Release -DLIBUNWINDTRAIL_BUILD_TESTS=OFF
cmake --build build/libunwindtrail
cmake --install build/libunwindtrail --prefix <prefix>

cmake -S libstacktrail -B build/libstacktrail -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=<prefix>
cmake --build build/libstacktrail
cmake --install build/libstacktrail --prefix <prefix>

cmake -S libstacktrail-cpp -B build/libstacktrail-cpp -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=<prefix>
cmake --build build/libstacktrail-cpp
cmake --install build/libstacktrail-cpp --prefix <prefix>
```

In your CMake project, with `-DCMAKE_PREFIX_PATH=<prefix>`:

```cmake
find_package(libstacktrail-cpp 0.2 CONFIG REQUIRED)
target_link_libraries(app PRIVATE stacktrail::stacktrail-cpp)
```

Compile your program with `-g`, otherwise the files and lines are missing.

On a Mac with Apple silicon, code that is compiled with `-fno-exceptions` also needs `-funwind-tables`, otherwise its
traces are empty or end too early. CMake adds the option to every target that links `stacktrail::stacktrail-cpp`. Add it
yourself if you build without CMake, and for other libraries in your program that are compiled with `-fno-exceptions`.

## More

- [Usage guide](../docs/usage.md#c-programs): all functions, and what to watch out for
- [Decision 0004](../docs/decisions/0004-library-for-cpp.md): why this library exists, and how it differs from
  `std::stacktrace` of GCC
