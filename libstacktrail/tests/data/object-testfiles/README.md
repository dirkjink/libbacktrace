# Expected output for object-testfiles

What libstacktrail has to report for files that other tools built. The tests
`libstacktrail.object_testfiles.test.*`
([source](../../../libstacktrail/object_testfiles.test.c)) read them.

## Where the input comes from

- **Repository:** <https://github.com/gimli-rs/object-testfiles>
- **Commit:** `45bbe3a8a29928fb220942dcf4b56e48622bac6a` of 2026-10-30
- **License:** the repository has none, so the input files are not copied here.
  Only the two files in `elf/yara-fuzzing/` come with a license.

`elf/base.expected` belongs to the file `elf/base` of that repository, and so on.
The scripts beside the input files (`*.sh`) show how most of them were built.
How to run the tests with a clone:
[toolset](../../../../docs/TOOLSET.md#test-tools).

## Format

```
# A comment.
syminfo 0x67a
  symbol main 0x67a 0x1c
pcinfo 0x67a
  frame -:0 main
```

A line without indentation is a lookup with `stacktrail_syminfo()` or
`stacktrail_pcinfo()`. The indented lines are its result, in this order:

- `symbol <name> <start> <size>`; the size is 0 where the format has none
- `frame <file>:<line> <function>`, inlined functions first
- `error <message> (<number>)`

`-` stands for a name that the library does not know.

## What the output was compared with

The library wrote the output. It was then compared with these tools:

| Tool | Version | Compared |
| --- | --- | --- |
| `llvm-nm` | 20.1.2 | name and start of each symbol |
| `llvm-symbolizer` | 20.1.2 | file, line and function of each frame, with inlined functions |

`llvm-dwarfdump` 20.1.2 listed the line tables that many of the addresses come
from. Not compared are the sizes of symbols and the 9 files for which
the library reports an error.

The differences are intended or known limits. Comments in the files name
those of single files; these are in several:

- Without a line table, `llvm-symbolizer` takes a file name from the symbol
  table. The library reports none.
- In ELF files, the library reports only functions and data objects, not symbols
  without a type such as `data_start`.
- In Mach-O files, it does not report the last symbol, because nothing says
  where it ends.

## A newer commit

Change the commit here, in `docs/TOOLSET.md` and in
`.github/workflows/build.yml`. Where a test then fails, compare the new result with
the tools above before changing the expected output. The input files that the tests read are
listed in `libstacktrail/cmake/libstacktrail-unit-tests.cmake`.
