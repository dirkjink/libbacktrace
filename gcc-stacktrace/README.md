# C++23 comparison for Stacktrail and GCC

These tests belong to the report [GCC-STACKTRACE.md](../GCC-STACKTRACE.md). They call only the public C++ interface. The small libraries and programs are built locally in a temporary directory. Every single observation starts a process of its own, so that the state of libstdc++ does not influence the next case.

## Running the tests

For Linux on x86-64 with glibc, Python 3.9 or newer, GNU binutils, XZ Utils and a GCC installation with the C++23 stacktrace enabled. With a GCC installation of your own, the headers, the linker archive and the runtime library must match. Of the archives present, the script chooses the first one with which the program can be linked. It tries `-lstdc++exp` first, then `-lstdc++_libbacktrace`.

```bash
python3 run.py --cxx g++ > local.json
python3 compare.py local.json
```

For several installed compilers, one file can be generated per version.

```bash
for compiler in g++-12 g++-13 g++-14 g++-15 g++-16
do
    command -v "$compiler" >/dev/null || continue
    if python3 run.py --cxx "$compiler" > "$compiler.json"
    then
        python3 compare.py "$compiler.json"
    fi
done
```

`--opt 0` or `--opt 2` limits the run to one optimization level. `--repeat 1` shortens the run. The default is both levels with three repetitions per case. If the standard library feature is missing or not enabled, the build fails. If GCC writes the assembler directive differently, the case for PR #181 can be skipped. The JSON entry under `checks` marks that.

## Reading the results

- `gcc-14.2-debian.json` contains the outputs measured for the report. Each entry under `observations` contains one or more groups of three: function name, file name and line number. For `module_after_lookup`, the first group is the earlier query and the second group is the measurement in the module.
- `<ROOT>` replaces the temporary directory including its leading slash. The test case `/build/<ROOT>/src/module.cpp` originally stood for something like `/build//tmp/stacktrail-…/src/module.cpp`.
- `checks` contains controls with readelf and addr2line, the comparison of the machine code, CRC32 and the XZ round trip. Variable checksums and offsets are ignored in the comparison.
- `compare.py` reports differences from the measurement supplied here. Exit code 1 indicates a difference. A successful fix or a different line assignment can also cause one. The reference result describes observed behavior and is not a target.
- `source-locations.csv` contains direct links to the relevant places in the source code for each GCC release examined. In GCC 12 and 13, the connection is in the header. From GCC 14 on, the functions are divided between the header and the implementation file.

On December 26, 2026, the tests were repeated on Ubuntu 24.04 (x86-64) with its GCC packages 13.3.0 and 14.2.0. Both gave the same observations as `gcc-14.2-debian.json` in all 24 cases, at both optimization levels.

## What the control experiments show

| Cases | Purpose |
|---|---|
| `absolute4/5`, `relative4/5` | The same compilation unit with absolute and relative file names under DWARF 4 and 5. |
| `module_first`, `module_after_*` | Before the module is loaded, there is either no query, only a capture, a single query or a complete resolution. |
| `absolute_file_and_directory` | The same instructions, with a DWARF 5 file entry that also names a directory. addr2line is queried at the start of the function and serves only to compare the path. |
| `debug_same`, `debug_other`, `debug_stale_first` | The same debug file in `.debug/`, with a different name or an additional older candidate. |
| `own_debug_and_symbol_only_link` | The library keeps its DWARF. The external candidate has only symbols. |
| `main_debug_*` | Separate control cases for the executable. Both variants had no line in the measurement for the report. |
| `no_dwarf_with_symbols` | Checks the name resolution through the symbol table. |
| `hidden_*`, `xz_*` | The local function name is only in the complete symbol table. All four XZ variants give the same bytes after decompression. |

The report explains how the cases relate to the individual bug descriptions. The tests cover neither all special cases of the source comparison nor Windows, macOS or AIX.
