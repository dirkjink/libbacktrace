# Expected output for the programs for other systems

What libstacktrail has to report for one small program,
[testing/foreign_program](../../../libstacktrail/testing/foreign_program/main.c),
built for other systems and processors. The tests
`libstacktrail.foreign_program.test.*`
([source](../../../libstacktrail/foreign_program.test.c)) build it anew in each
build directory and compare with these files. The
[testing guide](../../../../docs/testing.md#foreign-programs) shows how to run them.

## One file for each target

| File | Format | Compiler |
| --- | --- | --- |
| `x86_64-linux.txt`, `aarch64-linux.txt`, `riscv64-linux.txt` | ELF, 64 bits | Clang |
| `i686-linux.txt`, `armv7-linux.txt` | ELF, 32 bits | Clang |
| `gcc-linux.txt` | ELF, 64 bits | the GCC that builds the library, for its own processor |
| `x86_64-macos.txt`, `arm64-macos.txt` | Mach-O with a dSYM file | Clang |
| `x86_64-windows.txt`, `aarch64-windows.txt` | PE/COFF, PE32+ | Clang |
| `i686-windows.txt` | PE/COFF, PE32 | Clang |
| `gcc-x86_64-windows.txt` | PE/COFF, PE32+ | MinGW GCC |

## One section for each way to build

A section starts with the name of the program in brackets, for Windows with
`.exe`, and ends with an empty line. The
[build script](../../../tools/build_foreign_program.sh) defines the options.

| Section | Options | Targets | Content |
| --- | --- | --- | --- |
| `[dwarf4-O0]`, `[dwarf4-O2]`, `[dwarf5-O0]`, `[dwarf5-O2]` | `-g` with this DWARF version and optimization | all | lines |
| `[release]` | `-O2 -DNDEBUG`, without `-g` | all | names |
| `[stripped]` | `[release]` after `strip` | all | nothing |
| `[sections]` | each function in a section of its own, unused ones removed | Linux, Windows | lines |
| `[pie]` | position-independent | Linux with Clang | lines |
| `[zlib]`, `[zstd]` | compressed debug information | Linux with Clang | lines |
| `[dwarf64]` | the 64-bit format of DWARF | x86-64 and arm64 Linux with Clang | lines |

## One line for each lookup

Each line is the result of one call of `stacktrail_pcinfo()`: the address, two
spaces, and what the library knows about it. There are three kinds.

**Lines**, in programs with debug information:

```
[dwarf5-O2]
0x0000000000201253  inner inlined.h:15 < middle inlined.h:22 < nested main.c:40
```

Each frame is `<function> <file>:<line>`, without the directory of the file. The
innermost frame comes first, and `<` leads to its caller. Here the instruction
belongs to line 15 of `inlined.h` in `inner`, which is inlined into `middle` at line
22, which is inlined into `nested` at line 40 of `main.c`. These lines have a
comment `// AT <name>` in the source.

There are 15 lines, one for each call chain in the table `chains` of the test, in
its order. The address is the first one that leads to the chain. A chain that is
missing is an error. The chains cover these cases:

| Lines | Case |
| --- | --- |
| `plain`, `start` | an ordinary function |
| `same_name` twice | static functions with the same name in two source files |
| `middle < nested`, `inner < middle < nested` | inlined functions inside each other |
| `inner < twice` twice | the same function inlined at two places |
| `inner < loop`, `inner < second_file` | inlined into a loop, and in the second source file |
| `rare`, `split` twice | rarely executed code, which compilers may move elsewhere |
| `name_with_more_than_eight_characters` | a name that does not fit into a COFF symbol |
| `generated generated.y:501` | a file name and line from `#line` |

**Names**, in the release without debug information: only the symbol table is
left, so there is no file and no line.

```
[release]
0x0000000000201240  nested
```

**Nothing**, after `strip`: `?` stands for the missing name. The name in parentheses
is not from the library. It says which function is really there, from the symbols
before `strip`.

```
[stripped]
0x0000000000201240  ? (nested)
```

Both have 13 lines: the start of each function in the order of the source files,
with `generated` at the end. Inlined functions are not among them, since they have no
symbol. `never_called` is only here: no chain requires it, and `[sections]` does not
contain it.

## How the test compares

- **Everything but the addresses** must be equal, line by line.
- **The addresses are skipped.** They are those of the tools named below; other
  versions put the functions elsewhere. The test compares the addresses of the
  program at hand with `nm` instead.
- **Sections may be missing in the build**, not here: Clang before 19 cannot
  build the ones with DWARF 5 for Windows.

The test also checks what these files do not show: every address of every function,
not only the first one of a chain. Nothing may be known only for up to 15 addresses
between two functions, which are padding, and behind the last function. Compilers give
some instructions the line 0; these may be less than half of a function.

## Update

Each run writes its output, with the addresses at hand, to
`foreign-programs/<target>/programs.actual` below the build directory of the
package. After a change of the program or of the chains:

1. Run the tests; those that compare with an outdated file fail.
2. Compare `programs.actual` with the source, and with `llvm-symbolizer -i -f -e
   <program> <address>`; for macOS, `<program>` is the file in the `.dSYM` directory.
   The library wrote the output, so an error in it would
   otherwise become the expected result.
3. Copy it to `<target>.txt` here.

## What the output was compared with

The programs were built with Clang and LLD 20.1.2, GCC 13.3.0 and MinGW GCC 13 on
Ubuntu 24.04.

| Tool | Compared |
| --- | --- |
| `llvm-symbolizer` 20.1.2 | all 1125 lines with debug information: function, file and line of each frame |
| `llvm-nm` 20.1.2 and `nm` of GNU Binutils | all 312 starts of a function: name and address |

The one difference: for `split main.c:74` in optimized programs of GCC,
`llvm-symbolizer` says `split.cold`. GCC has moved that part of the function; the
symbol table names the part, the debug information the function.
