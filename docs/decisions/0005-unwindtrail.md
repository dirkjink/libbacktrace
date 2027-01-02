# 0005: Walk the stack with unwindtrail

Status: accepted, 2027-01-01

## Context

`stacktrail_full()` and `stacktrail_simple()` called `_Unwind_Backtrace()` of the
compiler directly. [unwindtrail](https://github.com/dirkjink/unwindtrail) is a library
of its own for this one task, with the same functions on every system that it supports. But
it does not support everything that stacktrail does:

- It needs a target that it knows and a compiler with C23 (GCC 13 or Clang 18). CI also
  tests stacktrail with GCC 12 on NetBSD and DragonFly BSD. 32-bit systems were missing
  at first; since the update of 2027-01-01 it supports i386 (on Linux only with GCC) and
  ARM (armhf).
- It ends a walk after 4096 frames, with an error. The unwinder of a compiler has no limit.

## Decision

- **Default:** unwindtrail walks the stack. The workspace builds it from the submodule
  `external/unwindtrail`; a package that is built on its own takes an installed
  `libunwindtrail`.
- **Otherwise the compiler:** without unwindtrail, because it does not support the target or
  is not installed, the library uses the `<unwind.h>` of the compiler as before. No
  platform is dropped. `LIBSTACKTRAIL_UNWINDER` chooses:

  | Value | Meaning |
  | --- | --- |
  | `auto` (default) | unwindtrail if it is available, else the compiler's unwinder |
  | `unwindtrail` | unwindtrail; an error if it is not available |
  | `compiler` | always the compiler's unwinder |

- **A trace that is cut off is reported:** the error callback gets "the backtrace is
  incomplete" after the last frame.
- **The sources stay the same for both:** they include `<unwind.h>`, which the target
  `unwindtrail::itanium` replaces.

## Consequences

- A static libstacktrail needs libunwindtrail when a program is linked. The CMake
  package finds it; without CMake, add `-lunwindtrail`.
- The workspace install does not contain libunwindtrail. It is installed separately into the
  same prefix ([DEP-21](https://dirkjink.github.io/cmake-canonical/spec/dependencies/#dep-21)).
- Only the result of unwindtrail is checked. The unwinders of some compilers return
  another result than "end of stack" at the end of a complete trace.
- **Signal handlers:** on Unix, unwindtrail promises that it allocates no memory and takes
  no lock itself, and tests it. The rest depends on the compiler's unwinder, as without
  unwindtrail. On Windows, also with MinGW, it promises nothing. The test
  `libstacktrail.signal.test` takes a backtrace in a handler.
- **CI names the unwinder** in the jobs that test Linux, macOS and Windows: with `auto`, an
  update could move a job from one to the other unnoticed. The job "i386 gcc" tests the
  compiler's.
- MSVC is still not supported: unwindtrail can walk the stack there, but stacktrail reads
  no PDB files.

## Register of the submodules {#register}

[DEP-23](https://dirkjink.github.io/cmake-canonical/spec/dependencies/#dep-23) of the
template. An update of the submodule changes this table in the same commit.

| Path | Version | Commit | License | Upstream | Linked by |
| --- | --- | --- | --- | --- | --- |
| `external/unwindtrail` | 0.4.0, not released | `9455280a1488faec7deee9e65e84d62955e128b4` | MIT | <https://github.com/dirkjink/unwindtrail> | `libstacktrail` (PRIVATE) |
