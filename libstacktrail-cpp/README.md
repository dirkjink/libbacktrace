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

## Build and use

Install the C library first, then this one to the same place. In the root directory of the repository:

```sh
cmake -S libstacktrail -B build/libstacktrail -DCMAKE_BUILD_TYPE=Release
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

## More

- [Usage guide](../docs/usage.md#c-programs): all functions, and what to watch out for
- [Decision 0004](../docs/decisions/0004-library-for-cpp.md): why this library exists, and how it differs from
  `std::stacktrace` of GCC
