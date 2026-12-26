#!/usr/bin/env python3
"""Exercise ordinary libstdc++ stacktrace lookups in fresh Linux/ELF processes."""
import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess as sp
import sys
import tempfile
import zlib


HERE = Path(__file__).resolve().parent


def run_tests(cxx, opt, repeat, root):
    root = root.resolve()
    src = root / "src"
    shutil.copytree(HERE / "src", src)
    build = root / "build"
    build.mkdir()
    (build / ".debug").mkdir()
    env = dict(os.environ, LC_ALL="C")
    for option in ("XZ_DEFAULTS", "XZ_OPT"):
        env.pop(option, None)

    def call(*args, binary=False):
        proc = sp.run(args, cwd=build, env=env, stdout=sp.PIPE, stderr=sp.PIPE, timeout=90)
        if proc.returncode:
            raise RuntimeError(f"{' '.join(map(str, args))}\n{proc.stderr.decode(errors='replace')}")
        return proc.stdout if binary else proc.stdout.decode(errors="replace").rstrip("\n")

    def norm(s):
        return s.replace(str(root), "<ROOT>")

    def read(name):
        return (build / name).read_bytes()

    def info(obj):
        return call("readelf", "--debug-dump=info", obj)

    def rawline(obj):
        return call("readelf", "--debug-dump=rawline", obj)

    def sections(obj):
        return call("readelf", "-SW", obj)

    def crc(name):
        return f"{zlib.crc32(read(name)):08x}"

    opts = ["-std=c++2b", opt, "-fno-optimize-sibling-calls"]
    data = {"compiler": call(cxx, "--version").splitlines()[0],
            "target": call(cxx, "-dumpmachine"), "system": [platform.system(), platform.machine()],
            "binutils": call("objcopy", "--version").splitlines()[0],
            "xz": call("xz", "--version").splitlines()[0], "options": opts,
            "repetitions": repeat, "checks": {}, "observations": {}}
    checks = data["checks"]
    rows = data["observations"]
    lib = None
    for name in ("stdc++exp", "stdc++_libbacktrace"):
        archive = call(cxx, "-print-file-name=lib" + name + ".a")
        if not Path(archive).is_file():
            continue
        try:
            call(cxx, *opts, "-g", "-gdwarf-5", src / "probe.cpp", "-l" + name, "-ldl", "-o", "absolute5")
        except RuntimeError as err:
            data[name + "_link_error"] = norm(str(err))
            continue
        lib = "-l" + name
        data.update(link_flag=lib, archive=archive, archive_sha256=sha256(Path(archive).read_bytes()).hexdigest())
        break
    if lib is None:
        raise RuntimeError("No std::stacktrace found that can be linked. " + str(data))

    def observe(label, *args, exe="absolute5"):
        trials = []
        for _ in range(repeat):
            values = []
            for line in norm(call("./" + exe, *args)).splitlines():
                name, path, number = line.split("\t")
                values.append([name, path, int(number)])
            if not values:
                raise RuntimeError("No output for " + label)
            trials.append(values)
        if not all(t == trials[0] for t in trials):
            raise RuntimeError("Repetitions differ for " + label + ": " + str(trials))
        rows[label] = trials[0]
        return trials[0][-1]

    for dwarf in ("4", "5"):
        for mode in ("absolute", "relative"):
            exe = mode + dwarf
            unit = src / "probe.cpp" if mode == "absolute" else "../src/probe.cpp"
            if exe != "absolute5":
                call(cxx, *opts, "-g", "-gdwarf-" + dwarf, unit, lib, "-ldl", "-o", exe)
            observe(exe, exe=exe)
            if mode == "relative":
                checks[exe] = [norm(s.strip()) for s in info(exe).splitlines() if "DW_AT_comp_dir" in s][:1]
                checks[exe] += [norm(s.strip()) for s in rawline(exe).splitlines() if "../src" in s][:2]

    module = src / "module.cpp"
    call(cxx, *opts, "-S", "-g", "-gdwarf-5", "-fPIC", module, "-o", "module.s")
    call(cxx, "-shared", "-fPIC", "-gdwarf-5", "module.s", "-o", "original.so")

    def install(name):
        shutil.copyfile(build / name, build / "module.so")

    install("original.so")
    observe("module_first", "before")
    observe("module_after_capture", "capture")
    for query in ("name", "file", "line"):
        observe("module_after_" + query, query)
    observe("module_after_lookup", "after")
    asm = (build / "module.s").read_text()
    pat = r'(?m)^(\s*\.file\s+1\s+)"' + re.escape(str(module)) + '"'
    altered, count = re.subn(pat, lambda m: m[1] + '"/build" "' + str(module) + '"', asm)
    if count == 1:
        (build / "rooted.s").write_text(altered)
        call(cxx, "-shared", "-fPIC", "-gdwarf-5", "rooted.s", "-o", "module.so")
        checks["dwarf5_line_table"] = [norm(s.strip()) for s in rawline("module.so").splitlines()
                                       if "/build" in s or "/src/module.cpp" in s]
        addr = next(line.split()[0] for line in call("nm", "-D", "--defined-only", "module.so").splitlines()
                    if line.endswith(" trail_module"))
        checks["addr2line_at_symbol_start"] = norm(call("addr2line", "-f", "-e", "module.so", "0x" + addr))
        for obj in ("original.so", "module.so"):
            call("objcopy", "-O", "binary", "-j", ".text", obj, obj + ".text")
        if read("original.so.text") != read("module.so.text"):
            raise RuntimeError("The code of the control and the test library differs")
        checks["identical_text"] = True
        observe("absolute_file_and_directory", "before")
    else:
        checks["absolute_file_and_directory"] = "SKIP: GCC emitted a different .file directive"

    call("objcopy", "--strip-debug", "original.so", "noline.so")
    install("noline.so")
    observe("no_dwarf_with_symbols", "before")
    call("objcopy", "--only-keep-debug", "original.so", "keep.dbg")
    checks["debug_crc32"] = crc("keep.dbg")
    for name, label in (("module.so", "debug_same"), ("otherx.so", "debug_other")):
        ref = ".debug/" + name
        shutil.copyfile(build / "keep.dbg", build / ref)
        call("objcopy", "--strip-debug", "--add-gnu-debuglink=" + ref, "original.so", "module.so")
        observe(label, "before")
        if label == "debug_other":
            shutil.copyfile(build / "noline.so", build / name)
            checks["stale_crc32"] = crc(name)
            if crc(name) == crc(ref):
                raise RuntimeError("CRC32 collision in test setup")
            observe("debug_stale_first", "before")
            (build / name).unlink()
        (build / ref).unlink()

    shutil.copyfile(build / "noline.so", build / ".debug/noline.db")
    call("objcopy", "--add-gnu-debuglink=.debug/noline.db", "original.so", "module.so")
    checks["dwarf_in_module_only"] = (".debug_info " in sections("module.so") and
                                      ".debug_info " not in sections(".debug/noline.db"))
    if not checks["dwarf_in_module_only"]:
        raise RuntimeError("Unexpected debug sections")
    observe("own_debug_and_symbol_only_link", "before")

    # Main executable controls are independent of the DSO experiment.
    for name, label in (("appmain.x", "main_debug_same"), ("dbgsymb.x", "main_debug_other")):
        ref = ".debug/" + name
        call("objcopy", "--only-keep-debug", "absolute5", ref)
        call("objcopy", "--strip-debug", "--add-gnu-debuglink=" + ref, "absolute5", "appmain.x")
        observe(label, exe="appmain.x")
        (build / ref).unlink()

    call(cxx, *opts, "-shared", "-fPIC", src / "mini.cpp", "-o", "mini.so")
    call("objcopy", "--strip-all", "mini.so", "tiny.so")
    install("mini.so")
    observe("hidden_unstripped", "before")
    install("tiny.so")
    observe("hidden_stripped", "before")
    for check, multi in [("crc32", False), ("crc64", False), ("sha256", False), ("crc32", True)]:
        label = "xz_" + check + ("_multi" if multi else "_single")
        args = ["--block-size=4096"] if multi else []
        blob = call("xz", "--threads=1", "--check=" + check, *args, "-c", "mini.so", binary=True)
        (build / "mini.xz").write_bytes(blob)
        if call("xz", "-dc", "mini.xz", binary=True) != read("mini.so"):
            raise RuntimeError("XZ round-trip failed")
        stat = next(s.split("\t") for s in call("xz", "--robot", "--list", "mini.xz").splitlines()
                    if s.startswith("file\t"))
        checks[label] = {"blocks": int(stat[2]), "check": stat[6], "identical_payload": True}
        if (int(stat[2]) > 1) != multi:
            raise RuntimeError("Unexpected number of XZ blocks")
        call("objcopy", "--add-section", ".gnu_debugdata=mini.xz", "tiny.so", "module.so")
        observe(label, "before")
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default=os.environ.get("CXX", "g++"))
    parser.add_argument("--repeat", type=int, default=3)
    parser.add_argument("--opt", choices=["0", "2", "both"], default="both")
    args = parser.parse_args()
    if args.repeat < 1:
        parser.error("--repeat must be positive")
    cxx = shutil.which(args.cxx)
    if not cxx:
        parser.error("compiler not found: " + args.cxx)
    result = []
    for opt in (["0", "2"] if args.opt == "both" else [args.opt]):
        with tempfile.TemporaryDirectory(prefix="stacktrail-") as root:
            result.append(run_tests(str(Path(cxx).absolute()), "-O" + opt, args.repeat, Path(root)))
    json.dump(result, sys.stdout, ensure_ascii=False, indent=2)
    print()


if __name__ == "__main__":
    main()
