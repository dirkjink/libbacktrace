# 0004: A library for C++ with the interface of std::stacktrace

Status: accepted, 2026-12-26

## Context

C++23 has `std::stacktrace`. In GCC, it is a thin layer over a copy of
libbacktrace, from which this project comes. Many programs cannot use it: it needs
C++23 and a standard library that was built with it. A C++ program that uses
`libstacktrail` directly has to write callbacks and a demangler of its own.

## Decision

A second package, `libstacktrail-cpp`, has the interface of `std::stacktrace` in the
namespace `stacktrail`. It uses `libstacktrail` through its public functions only, and
the C library does not change.

- **As in GCC:** an entry holds only an address, `current()` reads no debug
  information, and all traces share one state that is never freed.
- **No code of GCC:** its library is under the GPL with an exception, this project
  under BSD-3-Clause. The interface was written from the C++ standard.
- **C++17:** the oldest standard that the code needs. `<=>` and `std::format` are there
  if the standard library has them.
- **Types in `lower_case`:** a program moves over by changing the header and the
  namespace.
- **Demangler:** `abi::__cxa_demangle()` of the C++ runtime, not a copy.
- **Version 0.1.0:** unlike the C library, its interface may still change.

## Differences from std::stacktrace of GCC

Observed with GCC 13.3 and 14.2:

| | GCC | `libstacktrail-cpp` |
| --- | --- | --- |
| Inlined functions | One function for each address. The functions into which it was inlined are missing, even the one that was not inlined itself | All of them, in the text of a trace and from `frames()` |
| Errors while reading | Ignored | Passed to a handler, if one is set |
| No memory during a lookup | The exception passes through the C code of libbacktrace | It is kept, and thrown after the C code has returned |
| Text | A format of its own | The format of `stacktrail_print()` and the sanitizers |
| Module and address in its file | – | `find_module()` |

## Consequences

- It is not for signal handlers: it allocates memory. The C library remains the way there.
- In the text, a trace can have more lines than entries, so the number of a line is not
  always the index of an entry.
- The CI jobs for other platforms build both packages.
