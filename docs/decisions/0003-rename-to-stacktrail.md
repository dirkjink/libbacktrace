# 0003: Rename libbacktrace to stacktrail

Status: accepted, 2026-12-26

This project is a fork of
[ianlancetaylor/libbacktrace](https://github.com/ianlancetaylor/libbacktrace),
called "the original" here. Until now it had the same name. This page says why
that was a problem, and what changed.

## The problem

**The fork no longer behaves like the original.** The names promised a drop-in
replacement, which this library is not and does not want to be:

- Many defects are fixed, and a caller can see the difference.
- An error can be followed by frames: a part of the debug information that cannot
  be read no longer hides the rest.
- `backtrace_print()` writes the format of the sanitizers, one line per frame.
- AIX, HP-UX, OS/2 and MS-DOS are not supported.
- The headers and the CMake package have other names.

**Both libraries can end up in one program.** The library is meant mostly for
medium and large projects. Such a project often has dependencies that bring the
original with them, for example Boost.Stacktrace with its backend for
libbacktrace, and it can hardly prevent that. With the same names, this goes
wrong:

| Same name | What happens |
| --- | --- |
| Functions such as `backtrace_full()` | The linker reports duplicate definitions. Or it silently takes one of the two for all callers, and which one depends on the order of the libraries |
| The file `libbacktrace.a` | A second installation under the same prefix overwrites the first one; vcpkg refuses to install both |
| The package `libbacktrace` in a package manager | vcpkg has a port of this name, which builds the original. An overlay port of the same name would also give the fork to packages that expect the original |

The internal functions are affected too: C has no namespaces, and in a static
library, functions such as `backtrace_alloc()` are visible to the linker.

## Decision

Everything that a compiler, a linker or a package manager sees gets a name of its
own, the internal functions included:

| | Original | Now |
| --- | --- | --- |
| Repository | `libbacktrace` | `stacktrail` |
| Library file | `libbacktrace.a` | `libstacktrail.a` |
| Header | `<backtrace.h>` | `<libstacktrail/stacktrail.h>` |
| Header | `<backtrace-supported.h>` | `<libstacktrail/stacktrail_supported.h>` |
| CMake package and target | none | `libstacktrail`, `stacktrail::stacktrail` |
| Functions and types | `backtrace_…` | `stacktrail_…` |
| Enumerators and macros | `BACKTRACE_…` | `STACKTRAIL_…` |

The parameters and the order of the functions, types and members stay the same, so
moving a program over is mostly a replacement of the prefixes, see the
[README](https://github.com/dirkjink/stacktrail#coming-from-libbacktrace).

There are no aliases for the old names. They would bring the conflicts back.

## Why now

There is no release yet. After version 1.0.0, new names would break every program
that uses the library.

## Options not taken

- **Keep the names:** moving from the original stays easy, but the two cannot be
  used together, and the name promises a behavior that the library does not have.
- **Another name for the package only:** the conflicts of the files and functions
  stay.
- **Prefixed symbols as a build option,** as the sanitizers of GCC do with their
  copy of the original: every user would have to know about the problem first.

## Consequences

- Programs that used the fork under its old name must be changed once.
- Changes of the original are harder to port, because the names in a patch no
  longer match. They were ported by hand before, too
  ([decision 0001](0001-adopt-cmake-canonical.md)).
- The origin stays visible: the copyright notices and the license are unchanged,
  and the README names the original and its author.
- The branches `upstream-master` and `upstream-fixes`, the
  [documents about them](../upstream/upstream-fixes.md) and the older reports in
  `docs/assessment/` keep the old names.
- GitHub redirects the old address of the repository. The old address of the docs
  site is not redirected.
