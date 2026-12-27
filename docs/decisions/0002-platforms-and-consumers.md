# 0002: Platforms and consumers

Status: accepted, 2026-12-26

## Context

The upstream code has parts for systems that this fork never ran on, and the
README promised more platforms than the [toolset](../TOOLSET.md#platforms)
showed as tested. It was also open what a program that uses the library may
rely on: which C standard, and whether a shared library keeps its ABI.

## Decision

- **Platforms:** The code for AIX (the reader of XCOFF), HP-UX, OS/2 and MS-DOS
  is removed. The code for the BSDs and for targets with FDPIC stays, and the
  documents call it not tested. (Since December 2026, the BSDs are tested in part,
  see the [toolset](../TOOLSET.md#platforms).)
- **C standard:** The library is written in C17, but a program that uses it
  needs only C99, or C++. The CMake target therefore asks for C17 only for itself,
  unlike CMK-6 of the template, and the functional tests are compiled as C99.
- **Linking:** The library is small and meant to be linked statically. A shared
  library can be built, but its ABI is not promised to stay the same: programs are
  rebuilt after an update.

## Consequences

- `LIBSTACKTRAIL_PLATFORM` no longer has the value `xcoff`. On AIX, the
  configuration warns that there will be no backtraces.
- Upstream changes to `xcoff.c` are not ported.
- The API follows semantic versioning; nothing compares the ABI of two versions.
