# SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

# The unit tests of libstacktrail. Most of them check the backtrace of their
# own program, so one source is built several times: against variants of the
# library, with other debug information, and with the debug information
# removed, compressed or moved to another file.
#
# A test is named like its source (CMK-7), a variant after a further dot:
# libstacktrail.stacktrail.test, libstacktrail.stacktrail.test.alloc.

include(CheckLibraryExists)
include(CheckLinkerFlag)

# --- What tests are left out for ------------------------------------------------------
# Tests without their tools are not added, and without backtraces the programs
# do nothing. Neither may go unnoticed.
set(libstacktrail_missing "")
if(NOT STACKTRAIL_SUPPORTED)
  list(APPEND libstacktrail_missing "backtraces of this platform")
endif()
if(NOT CMAKE_USE_PTHREADS_INIT)
  list(APPEND libstacktrail_missing "POSIX threads")
endif()
set(libstacktrail_test_tools SH)
if(libstacktrail_platform STREQUAL "macho")
  list(APPEND libstacktrail_test_tools DSYMUTIL)
else()
  list(APPEND libstacktrail_test_tools OBJCOPY)
endif()
if(libstacktrail_platform STREQUAL "elf")
  list(APPEND libstacktrail_test_tools READELF NM XZ DWZ)
endif()
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SIZEOF_VOID_P EQUAL 8)
  # For the programs for other systems.
  list(APPEND libstacktrail_test_tools STRIP CLANG LD64_LLD LLVM_NM LLVM_STRIP LLVM_DSYMUTIL
    MINGW_GCC MINGW_NM MINGW_STRIP)
endif()
foreach(tool IN LISTS libstacktrail_test_tools)
  if(NOT LIBSTACKTRAIL_${tool})
    string(TOLOWER ${tool} tool)
    list(APPEND libstacktrail_missing ${tool})
  endif()
endforeach()
# Compilers and linkers do not know every form of debug information.
set(libstacktrail_compressions zlib-gnu zlib-gabi zstd)
if(libstacktrail_platform_is_native)
  check_c_compiler_flag(-gdwarf-5 LIBSTACKTRAIL_HAVE_DWARF5)
  if(NOT LIBSTACKTRAIL_HAVE_DWARF5)
    list(APPEND libstacktrail_missing "DWARF 5")
  endif()
endif()
if(libstacktrail_platform_is_native AND libstacktrail_platform STREQUAL "elf")
  check_c_compiler_flag(-flto LIBSTACKTRAIL_HAVE_LTO)
  if(NOT LIBSTACKTRAIL_HAVE_LTO)
    list(APPEND libstacktrail_missing "link time optimization")
  endif()
  check_c_compiler_flag(-gdwarf64 LIBSTACKTRAIL_HAVE_DWARF64)
  if(NOT LIBSTACKTRAIL_HAVE_DWARF64)
    list(APPEND libstacktrail_missing "64-bit DWARF")
  endif()
  foreach(format IN LISTS libstacktrail_compressions)
    string(MAKE_C_IDENTIFIER LIBSTACKTRAIL_LINKER_COMPRESSES_${format} supported)
    check_linker_flag(C LINKER:--compress-debug-sections=${format} ${supported})
    if(NOT ${supported})
      list(APPEND libstacktrail_missing "a linker that compresses with ${format}")
    endif()
  endforeach()
  check_linker_flag(C LINKER:--build-id LIBSTACKTRAIL_HAVE_BUILD_ID)
  if(NOT LIBSTACKTRAIL_HAVE_BUILD_ID)
    list(APPEND libstacktrail_missing "a linker with build IDs")
  endif()
endif()
if(libstacktrail_platform STREQUAL "elf")
  # The tests of the decompressors compare with the original libraries.
  check_library_exists(z compress "" LIBSTACKTRAIL_HAVE_ZLIB)
  check_library_exists(zstd ZSTD_compress "" LIBSTACKTRAIL_HAVE_ZSTD)
  check_library_exists(lzma lzma_auto_decoder "" LIBSTACKTRAIL_HAVE_LIBLZMA)
  foreach(library IN ITEMS zlib zstd liblzma)
    string(TOUPPER LIBSTACKTRAIL_HAVE_${library} found)
    if(NOT ${found})
      list(APPEND libstacktrail_missing "the library ${library}")
    endif()
  endforeach()
endif()
if(libstacktrail_missing)
  list(JOIN libstacktrail_missing ", " libstacktrail_missing)
  if(LIBSTACKTRAIL_REQUIRE_ALL_TESTS)
    message(FATAL_ERROR "libstacktrail: tests are left out, missing: ${libstacktrail_missing}")
  endif()
  message(STATUS "libstacktrail: tests are left out, missing: ${libstacktrail_missing}")
endif()

set(libstacktrail_platform_source libstacktrail/${libstacktrail_platform}/${libstacktrail_platform}.c)

# --- Variants of the library --------------------------------------------------------
# malloc() and read() instead of mmap().
libstacktrail_add_variant(alloc ${libstacktrail_unwind_sources} ${libstacktrail_platform_source}
  libstacktrail/read.c libstacktrail/alloc.c)
# Allocations that fail on request.
libstacktrail_add_variant(instrumented_alloc ${libstacktrail_unwind_sources} ${libstacktrail_platform_source}
  libstacktrail/read.c libstacktrail/testing/instrumented_alloc.c)
# An mmap() for memory that fails on request.
if(NOT STACKTRAIL_USES_MALLOC)
  libstacktrail_add_variant(failing_mmap ${libstacktrail_unwind_sources} ${libstacktrail_platform_source}
    ${libstacktrail_view_sources} libstacktrail/testing/failing_mmap.c)
endif()
# No unwinder: every backtrace reports an error.
libstacktrail_add_variant(nounwind libstacktrail/nounwind.c ${libstacktrail_platform_source}
  ${libstacktrail_view_sources} ${libstacktrail_alloc_sources})

# --- Every platform ---------------------------------------------------------------------
# DWARF units and object files that tests build in memory.
set(libstacktrail_object_file_sources
  ${PROJECT_SOURCE_DIR}/libstacktrail/testing/dwarf_unit.c
  ${PROJECT_SOURCE_DIR}/libstacktrail/testing/object_file.c)

# What is tested: the choice between unwindtrail and the compiler's unwinder,
#   the choice of a provider when the C driver does not supply one, and the
#   optional check with that same provider.
# Success criteria: use unwindtrail if it is there and not switched off; else the first working set of libraries, keep its
#   GetIPInfo result and select no unwinder if every link fails or
#   LIBSTACKTRAIL_HAVE_UNWIND is set to OFF.
# Why it matters: the C++ driver can link programs that the C driver cannot.
#   NetBSD and OpenBSD would silently build nounwind.c with such toolchains.
add_test(NAME libstacktrail.unwind.test
  COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_LIST_DIR}/libstacktrail-unwind.test.cmake)
set_tests_properties(libstacktrail.unwind.test PROPERTIES ${libstacktrail_test_properties})

libstacktrail_add_unit_test(libstacktrail/sort.test.c)
foreach(variant IN ITEMS "" alloc)
  if(variant)
    set(library VARIANT ${variant} LIBRARY libstacktrail_${variant})
  else()
    set(library)
  endif()
  libstacktrail_add_unit_test(libstacktrail/dwarf.test.c ${library})
  libstacktrail_add_unit_test(libstacktrail/mmap.test.c ${library}
    SOURCES ${libstacktrail_object_file_sources})
  libstacktrail_add_unit_test(libstacktrail/view.test.c ${library}
    SOURCES ${libstacktrail_object_file_sources})
  # Without a file format, the library does not open the file.
  if(NOT libstacktrail_platform STREQUAL "unknown")
    libstacktrail_add_unit_test(libstacktrail/state.test.c ${library}
      SOURCES ${libstacktrail_object_file_sources})
  endif()
endforeach()
libstacktrail_add_unit_test(libstacktrail/read.test.c SOURCES ${libstacktrail_object_file_sources})
libstacktrail_add_unit_test(libstacktrail/executable.test.c SOURCES ${libstacktrail_object_file_sources})
libstacktrail_add_unit_test(libstacktrail/error_callback.test.c)
libstacktrail_add_unit_test(libstacktrail/error_callback.test.c VARIANT nounwind
  LIBRARY libstacktrail_nounwind)

# DWARF units and object files in memory. In the variants "alloc", they are also
# damaged, and allocations fail on request.
libstacktrail_add_unit_test(libstacktrail/dwarf_forms.test.c SOURCES ${libstacktrail_object_file_sources})
libstacktrail_add_unit_test(libstacktrail/dwarf_forms.test.c VARIANT alloc
  LIBRARY libstacktrail_instrumented_alloc
  DEFINITIONS LIBSTACKTRAIL_TEST_FAILING_ALLOC
  SOURCES ${libstacktrail_object_file_sources})

if(CMAKE_USE_PTHREADS_INIT)
  libstacktrail_add_unit_test(libstacktrail/dwarf_nesting.test.c
    SOURCES ${libstacktrail_object_file_sources}
    LIBRARIES Threads::Threads)
endif()

# The reader of each object file format, on every platform: the test program,
# which most of them cannot read, and the files that the test of the reader
# writes.
if(HAVE_DL_ITERATE_PHDR)
  # The modules that the test names, not the test program and its libraries.
  set(libstacktrail_test_modules dl_iterate_phdr=libstacktrail_test_modules)
else()
  set(libstacktrail_test_modules)
endif()
foreach(format IN ITEMS elf_32 elf_64 macho pecoff unknown)
  string(REGEX MATCH "^[a-z]+" base ${format})
  string(REGEX MATCH "[0-9]+$" size ${format})
  if(size)
    libstacktrail_add_variant(format_${format} ${libstacktrail_unwind_sources} libstacktrail/elf/elf.c
      ${libstacktrail_view_sources} ${libstacktrail_alloc_sources})
    target_compile_definitions(libstacktrail_format_${format} PRIVATE STACKTRAIL_ELF_SIZE=${size})
  endif()

  foreach(alloc IN ITEMS "" alloc)
    set(variant ${size})
    set(definitions)
    if(size)
      list(APPEND definitions STACKTRAIL_ELF_SIZE=${size})
    endif()
    if(alloc)
      list(APPEND variant alloc)
      list(APPEND definitions LIBSTACKTRAIL_TEST_FAILING_ALLOC)
      set(allocator libstacktrail/read.c libstacktrail/testing/instrumented_alloc.c)
    else()
      set(allocator ${libstacktrail_view_sources} ${libstacktrail_alloc_sources})
    endif()
    list(JOIN variant "-" variant)
    set(library crafted_${format}${alloc})
    libstacktrail_add_variant(${library} ${libstacktrail_unwind_sources}
      libstacktrail/${base}/${base}.c ${allocator})
    if(size)
      target_compile_definitions(libstacktrail_${library} PRIVATE STACKTRAIL_ELF_SIZE=${size})
    endif()
    if(base STREQUAL "elf")
      # One directory per variant: they run at the same time and write a debug
      # file with the same build ID.
      set(build_id_dir ${PROJECT_BINARY_DIR}/crafted-build-id-${format}${alloc})
      target_compile_definitions(libstacktrail_${library} PRIVATE ${libstacktrail_test_modules}
        SYSTEM_BUILD_ID_DIR="${build_id_dir}/")
      list(APPEND definitions LIBSTACKTRAIL_TEST_BUILD_ID_DIR="${build_id_dir}")
    endif()
    libstacktrail_add_unit_test(libstacktrail/${base}/${base}.test.c VARIANT ${variant}
      LIBRARY libstacktrail_${library}
      DEFINITIONS ${definitions}
      SOURCES ${libstacktrail_object_file_sources})
  endforeach()

  if(NOT size)
    # Only the crafted ELF files need other definitions than the test program.
    add_library(libstacktrail_format_${format} ALIAS libstacktrail_crafted_${format})
  endif()
  libstacktrail_add_unit_test(libstacktrail/format.test.c VARIANT ${format}
    LIBRARY libstacktrail_format_${format})
endforeach()

# --- Files of other tools ---------------------------------------------------------------
# The files of https://github.com/gimli-rs/object-testfiles are not copied
# here, because that repository has no license; what the library has to report for them is
# in tests/data/object-testfiles/. The readers use the byte order and the pointers of the host:
# little-endian and 64 bits fit all of these files.
if(LIBSTACKTRAIL_OBJECT_TESTFILES_DIR)
  if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR NOT CMAKE_C_BYTE_ORDER STREQUAL "LITTLE_ENDIAN")
    message(FATAL_ERROR "LIBSTACKTRAIL_OBJECT_TESTFILES_DIR needs a 64-bit little-endian target.")
  endif()
  if(NOT EXISTS "${LIBSTACKTRAIL_OBJECT_TESTFILES_DIR}/elf/base")
    message(FATAL_ERROR "LIBSTACKTRAIL_OBJECT_TESTFILES_DIR: no object-testfiles in "
                        "\"${LIBSTACKTRAIL_OBJECT_TESTFILES_DIR}\".")
  endif()
  set(libstacktrail_testfiles_elf_32
    elf/base-loongarch32
    elf/base-relr-i686
    elf/nostd-mipsel
    elf/yara-fuzzing/crash-f1fd008da535b110853885221ebfaac3f262a1c1e280f10929f7b353c44996c8
  )
  set(libstacktrail_testfiles_elf_64
    dwarf/base-clang-g1
    dwarf/base-clang-g2
    dwarf/base-clang-macinfo
    dwarf/base-clang-macro
    dwarf/base-clang-split-v4
    dwarf/base-clang-split-v5
    dwarf/base-clang-split-v4.dwp
    dwarf/base-clang-split-v5.dwp
    dwarf/base-gcc-g1
    dwarf/base-gcc-g2
    dwarf/base-gcc-macro
    dwarf/base-gcc-split
    dwarf/base-gcc-split.dwp
    dwarf/cold
    dwarf/tombstone-loc-0
    dwarf/tombstone-loc-1
    dwarf/tombstone-loc-addend
    dwarf/tombstone-loc-max
    dwarf/tombstone-loc-minus2
    dwarf/tombstone-loclists-0
    dwarf/tombstone-loclists-addend
    dwarf/tombstone-loclists-max
    dwarf/tombstone-loclists-minus2
    elf/annobin-note
    elf/annobin-strtab
    elf/base
    elf/base-aarch64
    elf/base-debug.o
    elf/base-debug-zlib.o
    elf/base-debug-zstd.o
    elf/base-loongarch64
    elf/base-mips64el
    elf/base-mold-2.2
    elf/base-relr-x86_64
    elf/base-sframe
    elf/base-strip
    elf/base.debug
    elf/initarray
    elf/libbase.so
    elf/libexports.so
    elf/symtab_shndx.o
    elf/yara-fuzzing/crash-7dc27920ae1cb85333e7f2735a45014488134673
  )
  set(libstacktrail_testfiles_macho
    macho/base-aarch64
    macho/base-aarch64-codesign
    macho/base-x86_64
    macho/base-x86_64-debug.o
    macho/fixup-chains-arm64.dylib
    macho/fixup-chains-armv7k.dylib
    macho/fixup-dyldinfo.dylib
    macho/go-aarch64
    macho/go-x86_64
    macho/imports.bundle
    macho/libexports.dylib
    macho/static-aarch64
    macho/static-x86
  )
  set(libstacktrail_testfiles_pecoff
    pe/base.exe
    pe/base-gnu.exe
    pe/base.obj
    pe/export.dll
    pe/resource.exe
  )
  if(WIN32 OR CYGWIN)
    # The results differ there: C:\ is the start of an absolute path, and an
    # offset behind the end of all files is another error.
    list(REMOVE_ITEM libstacktrail_testfiles_pecoff pe/base-gnu.exe)
    list(REMOVE_ITEM libstacktrail_testfiles_elf_32
      elf/yara-fuzzing/crash-f1fd008da535b110853885221ebfaac3f262a1c1e280f10929f7b353c44996c8)
  endif()
  foreach(format IN ITEMS elf_32 elf_64 macho pecoff)
    libstacktrail_add_unit_test(libstacktrail/object_testfiles.test.c VARIANT ${format} NO_TEST
      LIBRARY libstacktrail_crafted_${format})
    set(name libstacktrail.object_testfiles.test.${format})
    # Rationale: in the source of ${name}
    add_test(NAME ${name} COMMAND ${name}
      ${LIBSTACKTRAIL_OBJECT_TESTFILES_DIR} ${PROJECT_SOURCE_DIR}/tests/data/object-testfiles
      ${libstacktrail_testfiles_${format}})
    set_tests_properties(${name} PROPERTIES ${libstacktrail_test_properties})
  endforeach()
endif()

# --- Programs for other systems ---------------------------------------------------------
# A small program that compilers build here for other systems and processors:
# with Clang and LLD, which need nothing else for a program without libraries,
# and with GCC for this system and for Windows, whose debug information differs.
# Only on Linux, and as above only where the readers fit the files.
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND LIBSTACKTRAIL_SH
    AND CMAKE_SIZEOF_VOID_P EQUAL 8 AND CMAKE_C_BYTE_ORDER STREQUAL "LITTLE_ENDIAN")
  # libstacktrail_add_foreign_program_test(<name> <format> <target> [<gcc> <nm> <strip>]),
  # the target as tools/build_foreign_program.sh takes it.
  function(libstacktrail_add_foreign_program_test name format target)
    set(tools CLANG=${LIBSTACKTRAIL_CLANG} LLD=${libstacktrail_lld_directory} NM=${LIBSTACKTRAIL_LLVM_NM}
      STRIP=${LIBSTACKTRAIL_LLVM_STRIP} DSYMUTIL=${LIBSTACKTRAIL_LLVM_DSYMUTIL})
    set(tool_files ${LIBSTACKTRAIL_CLANG} ${LIBSTACKTRAIL_LD64_LLD} ${LIBSTACKTRAIL_LLVM_NM}
      ${LIBSTACKTRAIL_LLVM_STRIP} ${LIBSTACKTRAIL_LLVM_DSYMUTIL})
    if(ARGC GREATER 3)
      set(tools GCC=${ARGV3} NM=${ARGV4} STRIP=${ARGV5})
      set(tool_files ${ARGV3} ${ARGV4} ${ARGV5})
    endif()
    set(source ${PROJECT_SOURCE_DIR}/libstacktrail/testing/foreign_program)
    set(output ${PROJECT_BINARY_DIR}/foreign-programs/${name})
    if(NOT TARGET libstacktrail.foreign_program.test.${format})
      string(COMPARE EQUAL ${format} macho is_macho)
      string(COMPARE NOTEQUAL ${format} pecoff finds_data)
      libstacktrail_add_unit_test(libstacktrail/foreign_program.test.c VARIANT ${format} NO_TEST
        LIBRARY libstacktrail_format_${format}
        DEFINITIONS LIBSTACKTRAIL_TEST_IS_MACHO=${is_macho} LIBSTACKTRAIL_TEST_FINDS_DATA=${finds_data}
        SOURCES ${libstacktrail_object_file_sources})
    endif()
    add_custom_command(OUTPUT ${output}/programs
      COMMAND ${CMAKE_COMMAND} -E env ${tools}
        ${LIBSTACKTRAIL_SH} ${PROJECT_SOURCE_DIR}/tools/build_foreign_program.sh
        ${target} ${source} ${output}
      DEPENDS ${PROJECT_SOURCE_DIR}/tools/build_foreign_program.sh
        ${source}/main.c ${source}/second.c ${source}/inlined.h
        # An update of a tool keeps its path, but changes the programs.
        ${tool_files}
      COMMENT "Building the program for ${target}"
      VERBATIM)
    set(test libstacktrail.foreign_program.test.${format}.${name})
    add_custom_target(${test} ALL DEPENDS ${output}/programs)
    # Rationale: in the source of libstacktrail.foreign_program.test.${format}
    add_test(NAME ${test} COMMAND libstacktrail.foreign_program.test.${format} ${source} ${output}/programs
      ${PROJECT_SOURCE_DIR}/tests/data/foreign-program/${name}.txt)
    set_tests_properties(${test} PROPERTIES ${libstacktrail_test_properties})
  endfunction()

  if(LIBSTACKTRAIL_CLANG AND LIBSTACKTRAIL_LD64_LLD AND LIBSTACKTRAIL_LLVM_NM AND LIBSTACKTRAIL_LLVM_STRIP
      AND LIBSTACKTRAIL_LLVM_DSYMUTIL)
    cmake_path(GET LIBSTACKTRAIL_LD64_LLD PARENT_PATH libstacktrail_lld_directory)
    libstacktrail_add_foreign_program_test(x86_64-linux elf_64 x86_64-linux-gnu)
    libstacktrail_add_foreign_program_test(aarch64-linux elf_64 aarch64-linux-gnu)
    libstacktrail_add_foreign_program_test(riscv64-linux elf_64 riscv64-linux-gnu)
    libstacktrail_add_foreign_program_test(i686-linux elf_32 i686-linux-gnu)
    libstacktrail_add_foreign_program_test(armv7-linux elf_32 armv7a-linux-gnueabi)
    libstacktrail_add_foreign_program_test(x86_64-macos macho x86_64-apple-macos11)
    libstacktrail_add_foreign_program_test(arm64-macos macho arm64-apple-macos11)
    libstacktrail_add_foreign_program_test(x86_64-windows pecoff x86_64-w64-windows-gnu)
    libstacktrail_add_foreign_program_test(aarch64-windows pecoff aarch64-w64-windows-gnu)
    libstacktrail_add_foreign_program_test(i686-windows pecoff i686-w64-windows-gnu)
  endif()
  if(CMAKE_C_COMPILER_ID STREQUAL "GNU" AND LIBSTACKTRAIL_NM AND LIBSTACKTRAIL_STRIP)
    libstacktrail_add_foreign_program_test(gcc-linux elf_64 gcc:linux
      ${CMAKE_C_COMPILER} ${LIBSTACKTRAIL_NM} ${LIBSTACKTRAIL_STRIP})
  endif()
  if(LIBSTACKTRAIL_MINGW_GCC AND LIBSTACKTRAIL_MINGW_NM AND LIBSTACKTRAIL_MINGW_STRIP)
    libstacktrail_add_foreign_program_test(gcc-x86_64-windows pecoff gcc:x86_64-w64-mingw32
      ${LIBSTACKTRAIL_MINGW_GCC} ${LIBSTACKTRAIL_MINGW_NM} ${LIBSTACKTRAIL_MINGW_STRIP})
  endif()
endif()

# --- Platform configuration ---------------------------------------------------------
# private/platform_config.h is the one file that tests the compiler's and the
# platform's macros (PLAT-4). Its test compares the flags with what CMake
# found; the tests below it show that a mistake does not compile (PLAT-6).
if(CMAKE_C_BYTE_ORDER STREQUAL "BIG_ENDIAN")
  set(libstacktrail_expected_order ORDER_BIG)
else()
  set(libstacktrail_expected_order ORDER_LITTLE)
endif()
if(WIN32 OR CYGWIN)
  set(libstacktrail_expected_dos_paths 1)
else()
  set(libstacktrail_expected_dos_paths 0)
endif()
set(libstacktrail_platform_config ${PROJECT_SOURCE_DIR}/libstacktrail/private/platform_config)
set(libstacktrail_expected_bsd)
foreach(system IN ITEMS FreeBSD DragonFly NetBSD OpenBSD)
  string(TOUPPER "${system}" flag)
  list(APPEND libstacktrail_expected_bsd
    "LIBSTACKTRAIL_TEST_EXPECTED_${flag}=$<STREQUAL:${CMAKE_SYSTEM_NAME},${system}>")
endforeach()
libstacktrail_add_unit_test(libstacktrail/private/platform_config.test.c DEFINITIONS
  ${libstacktrail_expected_bsd}
  LIBSTACKTRAIL_TEST_EXPECTED_ORDER=${libstacktrail_expected_order}
  LIBSTACKTRAIL_TEST_EXPECTED_DOS_PATHS=${libstacktrail_expected_dos_paths})
set(libstacktrail_compile_check ${CMAKE_COMMAND}
  -DCOMPILER=${CMAKE_C_COMPILER} -DINCLUDE_DIR=${PROJECT_SOURCE_DIR})
set(libstacktrail_compile_check_script -P ${PROJECT_SOURCE_DIR}/cmake/libstacktrail-expect-compile-error.cmake)

# What is tested: a flag name that does not exist, read in #if.
# Success criteria: platform_config.test.c with the flag ORDER_LITTEL does
#   not compile, and the diagnostic is the preprocessor's (GCC: "missing
#   binary operator", Clang: the undefined LIBSTACKTRAIL_FLAG_ORDER_LITTEL).
# Why it matters: with #ifdef, a mistyped name is false and the code
#   silently takes the other branch (PLAT-5).
add_test(NAME libstacktrail.private.platform_config.unknown-flag
  COMMAND ${libstacktrail_compile_check}
    "-DOPTIONS=-DLIBSTACKTRAIL_TEST_EXPECTED_ORDER=ORDER_LITTEL -DLIBSTACKTRAIL_TEST_EXPECTED_DOS_PATHS=0"
    -DSOURCE=${libstacktrail_platform_config}.test.c
    "-DEXPECTED=missing binary operator|LIBSTACKTRAIL_FLAG_ORDER_LITTEL"
    ${libstacktrail_compile_check_script})

# What is tested: a file that reads a flag without including the header.
# Success criteria: platform_config_not_included.c does not compile, and the
#   diagnostic is the preprocessor's (GCC: "missing binary operator", Clang:
#   the undefined LIBSTACKTRAIL_IS).
# Why it matters: a forgotten include would otherwise make every flag false
#   in that file (PLAT-5).
add_test(NAME libstacktrail.private.platform_config.not-included
  COMMAND ${libstacktrail_compile_check}
    -DSOURCE=${libstacktrail_platform_config}_not_included.c
    "-DEXPECTED=missing binary operator|LIBSTACKTRAIL_IS"
    ${libstacktrail_compile_check_script})

# What is tested: the header with a compiler that it does not know, simulated
#   by removing the macro __GNUC__.
# Success criteria: platform_config.test.c does not compile, with the
#   header's own message "unsupported compiler".
# Why it matters: the code needs attributes and builtin functions of GCC and
#   Clang; another compiler must stop the build with a clear message (PLAT-4).
add_test(NAME libstacktrail.private.platform_config.unsupported-compiler
  COMMAND ${libstacktrail_compile_check}
    "-DOPTIONS=-U__GNUC__ -DLIBSTACKTRAIL_TEST_EXPECTED_ORDER=${libstacktrail_expected_order} -DLIBSTACKTRAIL_TEST_EXPECTED_DOS_PATHS=${libstacktrail_expected_dos_paths}"
    -DSOURCE=${libstacktrail_platform_config}.test.c
    "-DEXPECTED=unsupported compiler"
    ${libstacktrail_compile_check_script})

# What is tested: the header with MSVC or with Clang for MSVC, simulated by
#   the macro _MSC_VER. __GNUC__ stays defined, as Clang can do there.
# Success criteria: platform_config.test.c does not compile, with the
#   header's own message "MSVC is not supported".
# Why it matters: such a program would have no backtraces, since its debug
#   information is in PDB files. The message says which compiler to use.
add_test(NAME libstacktrail.private.platform_config.msvc
  COMMAND ${libstacktrail_compile_check}
    "-DOPTIONS=-D_MSC_VER=1940 -DLIBSTACKTRAIL_TEST_EXPECTED_ORDER=${libstacktrail_expected_order} -DLIBSTACKTRAIL_TEST_EXPECTED_DOS_PATHS=${libstacktrail_expected_dos_paths}"
    -DSOURCE=${libstacktrail_platform_config}.test.c
    "-DEXPECTED=MSVC is not supported"
    ${libstacktrail_compile_check_script})

set_tests_properties(libstacktrail.private.platform_config.unknown-flag
  libstacktrail.private.platform_config.not-included libstacktrail.private.platform_config.unsupported-compiler
  libstacktrail.private.platform_config.msvc
  PROPERTIES ${libstacktrail_test_properties})

# --- The program's own debug information ------------------------------------------------
# Only where the platform directory reads the format of the target: with
# another one, the library cannot read the test program.
if(NOT libstacktrail_platform_is_native)
  return()
endif()

foreach(variant IN ITEMS "" alloc)
  if(variant)
    set(library VARIANT ${variant} LIBRARY libstacktrail_${variant})
    set(o)
  else()
    set(library)
    set(o OPTIONS -O)
  endif()
  libstacktrail_add_unit_test(libstacktrail/stacktrail.test.c ${library} ${o})
  # A function from a source file in another directory: a copy in the build
  # directory gives the line table a second directory.
  configure_file(libstacktrail/testing/fileline_other_directory.c
    ${PROJECT_BINARY_DIR}/generated/fileline_other_directory.c COPYONLY)
  libstacktrail_add_unit_test(libstacktrail/fileline.test.c ${library}
    SOURCES ${PROJECT_BINARY_DIR}/generated/fileline_other_directory.c)
  if(CMAKE_USE_PTHREADS_INIT)
    libstacktrail_add_unit_test(libstacktrail/threads.test.c ${library} LIBRARIES Threads::Threads)
  endif()
endforeach()
libstacktrail_add_unit_test(libstacktrail/module.test.c SOURCES ${libstacktrail_object_file_sources})
if(libstacktrail_platform STREQUAL "elf" AND HAVE_DL_ITERATE_PHDR AND LIBSTACKTRAIL_SH
    AND (HAVE_GETEXECPATH OR HAVE_KERN_PROC OR HAVE_KERN_PROC_ARGS OR CMAKE_SYSTEM_NAME STREQUAL "Linux"))
  # What is tested: the module of a program started with a relative argv[0].
  # Success criteria: after chdir, both the automatic and explicit paths
  #   yield an absolute module name that can be used to reopen the program.
  # Why it matters: the loader can retain the invocation name. CTest would
  #   hide the problem by starting the program with an absolute path.
  add_test(NAME libstacktrail.module.test.relative
    COMMAND ${LIBSTACKTRAIL_SH} -c [=[exec "./$1" "$2"]=] sh
      $<TARGET_FILE_NAME:libstacktrail.module.test> $<TARGET_FILE:libstacktrail.module.test>
    WORKING_DIRECTORY $<TARGET_FILE_DIR:libstacktrail.module.test>)
  set_tests_properties(libstacktrail.module.test.relative PROPERTIES ${libstacktrail_test_properties})
endif()
libstacktrail_add_unit_test(libstacktrail/moredata.test.c OPTIONS -O)
libstacktrail_add_unit_test(libstacktrail/print.test.c SOURCES ${libstacktrail_object_file_sources})
if(NOT STACKTRAIL_USES_MALLOC)
  libstacktrail_add_unit_test(libstacktrail/reserve.test.c LIBRARY libstacktrail_failing_mmap
    SOURCES ${libstacktrail_object_file_sources})
  libstacktrail_add_unit_test(libstacktrail/retry.test.c LIBRARY libstacktrail_failing_mmap
    SOURCES ${libstacktrail_object_file_sources})
endif()
libstacktrail_add_unit_test(libstacktrail/publish.test.c SOURCES ${libstacktrail_object_file_sources})
if(HAVE_GETIPINFO AND NOT WIN32 AND NOT CYGWIN)
  # Signals of POSIX, and an unwinder that knows an interrupted frame.
  libstacktrail_add_unit_test(libstacktrail/signal.test.c)
endif()
if(LIBSTACKTRAIL_HAVE_UNWIND)
  libstacktrail_add_unit_test(libstacktrail/long_stack.test.c)
endif()
libstacktrail_add_unit_test(libstacktrail/skip.test.c SOURCES ${libstacktrail_object_file_sources})
libstacktrail_add_unit_test(libstacktrail/skip.test.c VARIANT alloc
  LIBRARY libstacktrail_instrumented_alloc
  DEFINITIONS LIBSTACKTRAIL_TEST_FAILING_ALLOC
  SOURCES ${libstacktrail_object_file_sources})
libstacktrail_add_unit_test(libstacktrail/symtab.test.c OPTIONS -O)

libstacktrail_add_unit_test(libstacktrail/alloc.test.c LIBRARY libstacktrail_instrumented_alloc NO_TEST)
if(LIBSTACKTRAIL_SH)
  # What is tested: libstacktrail when an allocation fails.
  # Success criteria: for a sample of the allocations of a backtrace, each made
  #   to fail in a run of its own, the program ends without a crash
  #   (tools/run_alloc_test.sh, which chooses the sample).
  # Why it matters: backtraces are made when something is wrong already; out
  #   of memory must not turn into a crash or an endless loop.
  add_test(NAME libstacktrail.alloc.test COMMAND ${LIBSTACKTRAIL_SH}
    ${PROJECT_SOURCE_DIR}/tools/run_alloc_test.sh $<TARGET_FILE:libstacktrail.alloc.test>)
  set_tests_properties(libstacktrail.alloc.test PROPERTIES ${libstacktrail_test_properties})
endif()

if(LIBSTACKTRAIL_HAVE_DWARF5)
  libstacktrail_add_unit_test(libstacktrail/stacktrail.test.c VARIANT dwarf5 OPTIONS -gdwarf-5)
  libstacktrail_add_unit_test(libstacktrail/stacktrail.test.c VARIANT dwarf5-alloc
    LIBRARY libstacktrail_alloc OPTIONS -gdwarf-5)
endif()

# --- Debug information in another file ----------------------------------------------------
if(LIBSTACKTRAIL_SH AND LIBSTACKTRAIL_OBJCOPY AND NOT libstacktrail_platform STREQUAL "macho")
  foreach(kind IN ITEMS gnudebuglink gnudebuglinkfull)
    libstacktrail_add_processed_test(libstacktrail.stacktrail.test ${kind})
    if(libstacktrail_platform STREQUAL "pecoff")
      # Not implemented for PE/COFF: upstream issue #173. The program must run
      # to its end and find no names, or report that there is no debug info;
      # WILL_FAIL would accept any failure, also that it does not start.
      set_tests_properties(libstacktrail.stacktrail.test.${kind} PROPERTIES PASS_REGULAR_EXPRESSION
        "(missing file name or function name|no debug info in PE/COFF executable).*FAIL: stacktrail_full inline skip 2 moredata")
    endif()
  endforeach()
endif()

# --- Loaded modules of Windows --------------------------------------------------------------
if(WIN32 AND libstacktrail_platform STREQUAL "pecoff")
  add_library(libstacktrail_loaded_module MODULE libstacktrail/testing/loaded_module.c)
  target_compile_options(libstacktrail_loaded_module PRIVATE -g)
  # The program has symbols, but no line numbers.
  libstacktrail_add_unit_test(libstacktrail/pecoff/pecoff_dll.test.c
    SOURCES ${libstacktrail_object_file_sources}
    DEFINITIONS LIBSTACKTRAIL_TEST_DLL="$<TARGET_FILE:libstacktrail_loaded_module>"
    LINK_OPTIONS LINKER:--strip-debug)
  add_dependencies(libstacktrail.pecoff.pecoff_dll.test libstacktrail_loaded_module)

  foreach(source IN ITEMS pecoff_follow pecoff_loader_lock pecoff_retry)
    # These tests count the allocations or let them fail.
    if(source MATCHES "^pecoff_(follow|retry)$")
      set(library libstacktrail_instrumented_alloc)
    else()
      set(library libstacktrail)
    endif()
    libstacktrail_add_unit_test(libstacktrail/pecoff/${source}.test.c LIBRARY ${library}
      SOURCES ${libstacktrail_object_file_sources}
      DEFINITIONS LIBSTACKTRAIL_TEST_DLL="$<TARGET_FILE:libstacktrail_loaded_module>")
    add_dependencies(libstacktrail.pecoff.${source}.test libstacktrail_loaded_module)
  endforeach()

  # A plugin with its own copy of the library.
  add_library(libstacktrail_plugin MODULE libstacktrail/testing/plugin.c)
  target_link_libraries(libstacktrail_plugin PRIVATE libstacktrail)
  target_compile_features(libstacktrail_plugin PRIVATE c_std_17)
  libstacktrail_add_unit_test(libstacktrail/pecoff/pecoff_unload.test.c
    SOURCES ${libstacktrail_object_file_sources}
    DEFINITIONS LIBSTACKTRAIL_TEST_DLL="$<TARGET_FILE:libstacktrail_loaded_module>"
      LIBSTACKTRAIL_TEST_PLUGIN="$<TARGET_FILE:libstacktrail_plugin>")
  add_dependencies(libstacktrail.pecoff.pecoff_unload.test libstacktrail_loaded_module libstacktrail_plugin)
endif()

# --- Loaded modules of macOS ----------------------------------------------------------------
if(APPLE AND libstacktrail_platform STREQUAL "macho" AND CMAKE_C_COMPILER_ID STREQUAL "AppleClang"
    AND NOT CMAKE_OSX_ARCHITECTURES)
  # The variants of a processor that one file can have.
  if(CMAKE_SYSTEM_PROCESSOR STREQUAL "arm64")
    set(libstacktrail_architectures arm64 arm64e)
  else()
    set(libstacktrail_architectures x86_64 x86_64h)
  endif()
  add_library(libstacktrail_universal_module SHARED libstacktrail/testing/universal_module.c)
  set_target_properties(libstacktrail_universal_module PROPERTIES
    OSX_ARCHITECTURES "${libstacktrail_architectures}")
  target_include_directories(libstacktrail_universal_module PRIVATE ${PROJECT_SOURCE_DIR})
  libstacktrail_add_unit_test(libstacktrail/macho/macho_universal.test.c
    SOURCES ${libstacktrail_object_file_sources}
    DEFINITIONS LIBSTACKTRAIL_TEST_MODULE="$<TARGET_FILE:libstacktrail_universal_module>")
  add_dependencies(libstacktrail.macho.macho_universal.test libstacktrail_universal_module)
endif()

if(NOT libstacktrail_platform STREQUAL "elf")
  return()
endif()

# --- ELF only -------------------------------------------------------------------------------
if(LIBSTACKTRAIL_HAVE_LTO)
  libstacktrail_add_unit_test(libstacktrail/stacktrail.test.c VARIANT lto OPTIONS -O -flto LINK_OPTIONS -flto)
endif()

# Two plugins that differ only in the name of their function, so that the system
# can load one where the other was.
if(HAVE_DL_FIND_OBJECT AND LIBSTACKTRAIL_HAVE_NO_FDPIC AND libstacktrail_platform_is_native
    AND CMAKE_USE_PTHREADS_INIT)
  foreach(name IN ITEMS first other)
    add_library(libstacktrail_${name}_module MODULE libstacktrail/testing/named_module.c)
    target_compile_definitions(libstacktrail_${name}_module PRIVATE MODULE_FUNCTION=${name}_function)
    target_compile_options(libstacktrail_${name}_module PRIVATE -g)
  endforeach()
  libstacktrail_add_unit_test(libstacktrail/elf/elf_dlopen.test.c LIBRARY libstacktrail_failing_mmap
    SOURCES ${libstacktrail_object_file_sources}
    DEFINITIONS LIBSTACKTRAIL_TEST_FIRST="$<TARGET_FILE:libstacktrail_first_module>"
      LIBSTACKTRAIL_TEST_OTHER="$<TARGET_FILE:libstacktrail_other_module>"
    LIBRARIES Threads::Threads ${CMAKE_DL_LIBS})
  add_dependencies(libstacktrail.elf.elf_dlopen.test libstacktrail_first_module libstacktrail_other_module)
endif()

# 64-bit DWARF: with GCC, the line tables come from the assembler, which writes
# them in the 32-bit format.
if(LIBSTACKTRAIL_HAVE_DWARF5 AND LIBSTACKTRAIL_HAVE_DWARF64)
  libstacktrail_add_unit_test(libstacktrail/stacktrail.test.c VARIANT dwarf64
    OPTIONS -gdwarf-5 -gdwarf64)
endif()

# Compressed debug sections.
foreach(format IN LISTS libstacktrail_compressions)
  string(MAKE_C_IDENTIFIER LIBSTACKTRAIL_LINKER_COMPRESSES_${format} supported)
  if(${supported})
    libstacktrail_add_unit_test(libstacktrail/stacktrail.test.c VARIANT ${format}
      LINK_OPTIONS LINKER:--compress-debug-sections=${format})
    libstacktrail_add_unit_test(libstacktrail/stacktrail.test.c VARIANT ${format}-alloc
      LIBRARY libstacktrail_alloc LINK_OPTIONS LINKER:--compress-debug-sections=${format})
  endif()
endforeach()

if(NOT LIBSTACKTRAIL_SH OR NOT LIBSTACKTRAIL_OBJCOPY)
  return()
endif()

# A program without debug information; linked statically, so that no shared
# library has any either.
cmake_push_check_state(RESET)
set(CMAKE_REQUIRED_LINK_OPTIONS -static)
check_c_source_compiles("int main(void) { return 0; }" LIBSTACKTRAIL_LINKS_STATICALLY)
cmake_pop_check_state()
libstacktrail_add_unit_test(libstacktrail/stripped.test.c NO_TEST OPTIONS -O
  LINK_OPTIONS $<$<BOOL:${LIBSTACKTRAIL_LINKS_STATICALLY}>:-static>)
libstacktrail_add_processed_test(libstacktrail.stripped.test stripped)

if(LIBSTACKTRAIL_DWZ)
  libstacktrail_add_processed_test(libstacktrail.stacktrail.test dwz)
  libstacktrail_add_processed_test(libstacktrail.stacktrail.test dwz-gnudebuglink)
endif()
if(LIBSTACKTRAIL_XZ AND LIBSTACKTRAIL_NM)
  libstacktrail_add_processed_test(libstacktrail.symtab.test minidebug)
endif()

# Debug files found by build ID, in a directory of the build tree.
if(LIBSTACKTRAIL_HAVE_BUILD_ID AND LIBSTACKTRAIL_READELF)
  libstacktrail_add_variant(elf_for_test ${libstacktrail_unwind_sources} libstacktrail/elf/elf.c
    ${libstacktrail_view_sources} ${libstacktrail_alloc_sources})
  target_compile_definitions(libstacktrail_elf_for_test PRIVATE
    SYSTEM_BUILD_ID_DIR="${libstacktrail_test_build_id_dir}")
  # A program and a build ID of its own per kind: equal programs would get
  # the same ID and overwrite each other's debug file.
  foreach(kind IN ITEMS buildid buildidfull)
    string(SHA1 build_id ${kind})
    set(build_id_option LINKER:--build-id=0x${build_id})
    libstacktrail_add_unit_test(libstacktrail/stacktrail.test.c VARIANT ${kind}-input NO_TEST
      LIBRARY libstacktrail_elf_for_test LINK_OPTIONS ${build_id_option})
    libstacktrail_add_processed_test(libstacktrail.stacktrail.test.${kind}-input ${kind})
    if(LIBSTACKTRAIL_DWZ)
      string(SHA1 build_id dwz-${kind})
      set(build_id_option LINKER:--build-id=0x${build_id})
      libstacktrail_add_unit_test(libstacktrail/stacktrail.test.c VARIANT dwz-${kind}-input NO_TEST
        LIBRARY libstacktrail_elf_for_test LINK_OPTIONS ${build_id_option})
      libstacktrail_add_processed_test(libstacktrail.stacktrail.test.dwz-${kind}-input dwz-${kind})
    endif()
  endforeach()
  if(LIBSTACKTRAIL_XZ AND LIBSTACKTRAIL_NM)
    string(SHA1 build_id minidebug2)
    libstacktrail_add_unit_test(libstacktrail/symtab.test.c VARIANT minidebug2-input NO_TEST OPTIONS -O
      LIBRARY libstacktrail_elf_for_test LINK_OPTIONS LINKER:--build-id=0x${build_id})
    libstacktrail_add_processed_test(libstacktrail.symtab.test.minidebug2-input minidebug2)
  endif()
endif()
