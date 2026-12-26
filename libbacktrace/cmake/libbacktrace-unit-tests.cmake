# SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause

# The unit tests of libbacktrace. Most of them check the backtrace of their
# own program, so one source is built several times: against variants of the
# library, with other debug information, and with the debug information
# removed, compressed or moved to another file.
#
# A test is named like its source (CMK-7), a variant after a further dot:
# libbacktrace.backtrace.test, libbacktrace.backtrace.test.alloc.

include(CheckLibraryExists)
include(CheckLinkerFlag)

# --- What tests are left out for ------------------------------------------------------
# Tests without their tools are not added, and without backtraces the programs
# do nothing. Neither may go unnoticed.
set(libbacktrace_missing "")
if(NOT BACKTRACE_SUPPORTED)
  list(APPEND libbacktrace_missing "backtraces of this platform")
endif()
if(NOT CMAKE_USE_PTHREADS_INIT)
  list(APPEND libbacktrace_missing "POSIX threads")
endif()
set(libbacktrace_test_tools SH)
if(libbacktrace_platform STREQUAL "macho")
  list(APPEND libbacktrace_test_tools DSYMUTIL)
else()
  list(APPEND libbacktrace_test_tools OBJCOPY)
endif()
if(libbacktrace_platform STREQUAL "elf")
  list(APPEND libbacktrace_test_tools READELF NM XZ DWZ)
endif()
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SIZEOF_VOID_P EQUAL 8)
  # For the programs for other systems.
  list(APPEND libbacktrace_test_tools STRIP CLANG LD64_LLD LLVM_NM LLVM_STRIP LLVM_DSYMUTIL
    MINGW_GCC MINGW_NM MINGW_STRIP)
endif()
foreach(tool IN LISTS libbacktrace_test_tools)
  if(NOT LIBBACKTRACE_${tool})
    string(TOLOWER ${tool} tool)
    list(APPEND libbacktrace_missing ${tool})
  endif()
endforeach()
# Compilers and linkers do not know every form of debug information.
set(libbacktrace_compressions zlib-gnu zlib-gabi zstd)
if(libbacktrace_platform_is_native)
  check_c_compiler_flag(-gdwarf-5 LIBBACKTRACE_HAVE_DWARF5)
  if(NOT LIBBACKTRACE_HAVE_DWARF5)
    list(APPEND libbacktrace_missing "DWARF 5")
  endif()
endif()
if(libbacktrace_platform_is_native AND libbacktrace_platform STREQUAL "elf")
  check_c_compiler_flag(-flto LIBBACKTRACE_HAVE_LTO)
  if(NOT LIBBACKTRACE_HAVE_LTO)
    list(APPEND libbacktrace_missing "link time optimization")
  endif()
  check_c_compiler_flag(-gdwarf64 LIBBACKTRACE_HAVE_DWARF64)
  if(NOT LIBBACKTRACE_HAVE_DWARF64)
    list(APPEND libbacktrace_missing "64-bit DWARF")
  endif()
  foreach(format IN LISTS libbacktrace_compressions)
    string(MAKE_C_IDENTIFIER LIBBACKTRACE_LINKER_COMPRESSES_${format} supported)
    check_linker_flag(C LINKER:--compress-debug-sections=${format} ${supported})
    if(NOT ${supported})
      list(APPEND libbacktrace_missing "a linker that compresses with ${format}")
    endif()
  endforeach()
  check_linker_flag(C LINKER:--build-id LIBBACKTRACE_HAVE_BUILD_ID)
  if(NOT LIBBACKTRACE_HAVE_BUILD_ID)
    list(APPEND libbacktrace_missing "a linker with build IDs")
  endif()
endif()
if(libbacktrace_platform STREQUAL "elf")
  # The tests of the decompressors compare with the original libraries.
  check_library_exists(z compress "" LIBBACKTRACE_HAVE_ZLIB)
  check_library_exists(zstd ZSTD_compress "" LIBBACKTRACE_HAVE_ZSTD)
  check_library_exists(lzma lzma_auto_decoder "" LIBBACKTRACE_HAVE_LIBLZMA)
  foreach(library IN ITEMS zlib zstd liblzma)
    string(TOUPPER LIBBACKTRACE_HAVE_${library} found)
    if(NOT ${found})
      list(APPEND libbacktrace_missing "the library ${library}")
    endif()
  endforeach()
endif()
if(libbacktrace_missing)
  list(JOIN libbacktrace_missing ", " libbacktrace_missing)
  if(LIBBACKTRACE_REQUIRE_ALL_TESTS)
    message(FATAL_ERROR "libbacktrace: tests are left out, missing: ${libbacktrace_missing}")
  endif()
  message(STATUS "libbacktrace: tests are left out, missing: ${libbacktrace_missing}")
endif()

set(libbacktrace_platform_source libbacktrace/${libbacktrace_platform}/${libbacktrace_platform}.c)

# --- Variants of the library --------------------------------------------------------
# malloc() and read() instead of mmap().
libbacktrace_add_variant(alloc ${libbacktrace_unwind_sources} ${libbacktrace_platform_source}
  libbacktrace/read.c libbacktrace/alloc.c)
# Allocations that fail on request.
libbacktrace_add_variant(instrumented_alloc ${libbacktrace_unwind_sources} ${libbacktrace_platform_source}
  libbacktrace/read.c libbacktrace/testing/instrumented_alloc.c)
# No unwinder: every backtrace reports an error.
libbacktrace_add_variant(nounwind libbacktrace/nounwind.c ${libbacktrace_platform_source}
  ${libbacktrace_view_sources} ${libbacktrace_alloc_sources})

# --- Every platform ---------------------------------------------------------------------
# DWARF units and object files that tests build in memory.
set(libbacktrace_object_file_sources
  ${PROJECT_SOURCE_DIR}/libbacktrace/testing/dwarf_unit.c
  ${PROJECT_SOURCE_DIR}/libbacktrace/testing/object_file.c)

foreach(variant IN ITEMS "" alloc)
  if(variant)
    set(library VARIANT ${variant} LIBRARY libbacktrace_${variant})
  else()
    set(library)
  endif()
  libbacktrace_add_unit_test(libbacktrace/dwarf.test.c ${library})
  libbacktrace_add_unit_test(libbacktrace/mmap.test.c ${library}
    SOURCES ${libbacktrace_object_file_sources})
  libbacktrace_add_unit_test(libbacktrace/sort.test.c ${library})
  libbacktrace_add_unit_test(libbacktrace/view.test.c ${library}
    SOURCES ${libbacktrace_object_file_sources})
  # Without a file format, the library does not open the file.
  if(NOT libbacktrace_platform STREQUAL "unknown")
    libbacktrace_add_unit_test(libbacktrace/state.test.c ${library}
      SOURCES ${libbacktrace_object_file_sources})
  endif()
endforeach()
libbacktrace_add_unit_test(libbacktrace/read.test.c SOURCES ${libbacktrace_object_file_sources})
libbacktrace_add_unit_test(libbacktrace/executable.test.c SOURCES ${libbacktrace_object_file_sources})
libbacktrace_add_unit_test(libbacktrace/error_callback.test.c)
libbacktrace_add_unit_test(libbacktrace/error_callback.test.c VARIANT nounwind
  LIBRARY libbacktrace_nounwind)

# DWARF units and object files in memory. In the variants "alloc", they are also
# damaged, and allocations fail on request.
libbacktrace_add_unit_test(libbacktrace/dwarf_forms.test.c SOURCES ${libbacktrace_object_file_sources})
libbacktrace_add_unit_test(libbacktrace/dwarf_forms.test.c VARIANT alloc
  LIBRARY libbacktrace_instrumented_alloc
  DEFINITIONS LIBBACKTRACE_TEST_FAILING_ALLOC
  SOURCES ${libbacktrace_object_file_sources})

if(CMAKE_USE_PTHREADS_INIT)
  libbacktrace_add_unit_test(libbacktrace/dwarf_nesting.test.c
    SOURCES ${libbacktrace_object_file_sources}
    LIBRARIES Threads::Threads)
endif()

# The reader of each object file format, on every platform: the test program,
# which most of them cannot read, and the files that the test of the reader
# writes.
if(HAVE_DL_ITERATE_PHDR)
  # The modules that the test names, not the test program and its libraries.
  set(libbacktrace_test_modules dl_iterate_phdr=libbacktrace_test_modules)
else()
  set(libbacktrace_test_modules)
endif()
foreach(format IN ITEMS elf_32 elf_64 macho pecoff unknown xcoff_32 xcoff_64)
  string(REGEX MATCH "^[a-z]+" base ${format})
  string(REGEX MATCH "[0-9]+$" size ${format})
  libbacktrace_add_variant(format_${format} ${libbacktrace_unwind_sources} libbacktrace/${base}/${base}.c
    ${libbacktrace_view_sources} ${libbacktrace_alloc_sources})
  if(size)
    string(TOUPPER ${base} macro)
    target_compile_definitions(libbacktrace_format_${format} PRIVATE BACKTRACE_${macro}_SIZE=${size})
  endif()
  libbacktrace_add_unit_test(libbacktrace/format.test.c VARIANT ${format}
    LIBRARY libbacktrace_format_${format})

  foreach(alloc IN ITEMS "" alloc)
    set(variant ${size})
    set(definitions)
    if(size)
      list(APPEND definitions BACKTRACE_${macro}_SIZE=${size})
    endif()
    if(alloc)
      list(APPEND variant alloc)
      list(APPEND definitions LIBBACKTRACE_TEST_FAILING_ALLOC)
      set(allocator libbacktrace/read.c libbacktrace/testing/instrumented_alloc.c)
    else()
      set(allocator ${libbacktrace_view_sources} ${libbacktrace_alloc_sources})
    endif()
    list(JOIN variant "-" variant)
    set(library crafted_${format}${alloc})
    libbacktrace_add_variant(${library} ${libbacktrace_unwind_sources}
      libbacktrace/${base}/${base}.c ${allocator})
    if(size)
      target_compile_definitions(libbacktrace_${library} PRIVATE BACKTRACE_${macro}_SIZE=${size})
    endif()
    if(base STREQUAL "elf")
      # One directory per variant: they run at the same time and write a debug
      # file with the same build ID.
      set(build_id_dir ${PROJECT_BINARY_DIR}/crafted-build-id-${format}${alloc})
      target_compile_definitions(libbacktrace_${library} PRIVATE ${libbacktrace_test_modules}
        SYSTEM_BUILD_ID_DIR="${build_id_dir}/")
      list(APPEND definitions LIBBACKTRACE_TEST_BUILD_ID_DIR="${build_id_dir}")
    endif()
    if(base STREQUAL "xcoff")
      # The modules that the test names, on every system.
      target_compile_definitions(libbacktrace_${library} PRIVATE loadquery=libbacktrace_test_loadquery)
      if(NOT HAVE_LOADQUERY)
        target_compile_definitions(libbacktrace_${library} PRIVATE HAVE_LOADQUERY)
        target_include_directories(libbacktrace_${library} PUBLIC libbacktrace/testing/aix)
      endif()
    endif()
    libbacktrace_add_unit_test(libbacktrace/${base}/${base}.test.c VARIANT ${variant}
      LIBRARY libbacktrace_${library}
      DEFINITIONS ${definitions}
      SOURCES ${libbacktrace_object_file_sources})
  endforeach()
endforeach()

# --- Files of other tools ---------------------------------------------------------------
# The files of https://github.com/gimli-rs/object-testfiles are not copied
# here, because that repository has no license; what the library has to report for them is
# in tests/data/object-testfiles/. The readers use the byte order and the pointers of the host:
# little-endian and 64 bits fit all of these files.
if(LIBBACKTRACE_OBJECT_TESTFILES_DIR)
  if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR NOT CMAKE_C_BYTE_ORDER STREQUAL "LITTLE_ENDIAN")
    message(FATAL_ERROR "LIBBACKTRACE_OBJECT_TESTFILES_DIR needs a 64-bit little-endian target.")
  endif()
  if(NOT EXISTS "${LIBBACKTRACE_OBJECT_TESTFILES_DIR}/elf/base")
    message(FATAL_ERROR "LIBBACKTRACE_OBJECT_TESTFILES_DIR: no object-testfiles in "
                        "\"${LIBBACKTRACE_OBJECT_TESTFILES_DIR}\".")
  endif()
  set(libbacktrace_testfiles_elf_32
    elf/base-loongarch32
    elf/base-relr-i686
    elf/nostd-mipsel
    elf/yara-fuzzing/crash-f1fd008da535b110853885221ebfaac3f262a1c1e280f10929f7b353c44996c8
  )
  set(libbacktrace_testfiles_elf_64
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
  set(libbacktrace_testfiles_macho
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
  set(libbacktrace_testfiles_pecoff
    pe/base.exe
    pe/base-gnu.exe
    pe/base.obj
    pe/export.dll
    pe/resource.exe
  )
  set(libbacktrace_testfiles_xcoff_32
    xcoff/base32.xcoff
  )
  set(libbacktrace_testfiles_xcoff_64
    xcoff/base.xcoff
  )
  if(WIN32 OR CYGWIN)
    # The results differ there: C:\ is the start of an absolute path, and an
    # offset behind the end of all files is another error.
    list(REMOVE_ITEM libbacktrace_testfiles_pecoff pe/base-gnu.exe)
    list(REMOVE_ITEM libbacktrace_testfiles_elf_32
      elf/yara-fuzzing/crash-f1fd008da535b110853885221ebfaac3f262a1c1e280f10929f7b353c44996c8)
  endif()
  foreach(format IN ITEMS elf_32 elf_64 macho pecoff xcoff_32 xcoff_64)
    libbacktrace_add_unit_test(libbacktrace/object_testfiles.test.c VARIANT ${format} NO_TEST
      LIBRARY libbacktrace_crafted_${format})
    set(name libbacktrace.object_testfiles.test.${format})
    # Rationale: in the source of ${name}
    add_test(NAME ${name} COMMAND ${name}
      ${LIBBACKTRACE_OBJECT_TESTFILES_DIR} ${PROJECT_SOURCE_DIR}/tests/data/object-testfiles
      ${libbacktrace_testfiles_${format}})
    set_tests_properties(${name} PROPERTIES ${libbacktrace_test_properties})
  endforeach()
endif()

# --- Programs for other systems ---------------------------------------------------------
# A small program that compilers build here for other systems and processors:
# with Clang and LLD, which need nothing else for a program without libraries,
# and with GCC for this system and for Windows, whose debug information differs.
# Only on Linux, and as above only where the readers fit the files.
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND LIBBACKTRACE_SH
    AND CMAKE_SIZEOF_VOID_P EQUAL 8 AND CMAKE_C_BYTE_ORDER STREQUAL "LITTLE_ENDIAN")
  # libbacktrace_add_foreign_program_test(<name> <format> <target> [<gcc> <nm> <strip>]),
  # the target as tools/build_foreign_program.sh takes it.
  function(libbacktrace_add_foreign_program_test name format target)
    set(tools CLANG=${LIBBACKTRACE_CLANG} LLD=${libbacktrace_lld_directory} NM=${LIBBACKTRACE_LLVM_NM}
      STRIP=${LIBBACKTRACE_LLVM_STRIP} DSYMUTIL=${LIBBACKTRACE_LLVM_DSYMUTIL})
    set(tool_files ${LIBBACKTRACE_CLANG} ${LIBBACKTRACE_LD64_LLD} ${LIBBACKTRACE_LLVM_NM}
      ${LIBBACKTRACE_LLVM_STRIP} ${LIBBACKTRACE_LLVM_DSYMUTIL})
    if(ARGC GREATER 3)
      set(tools GCC=${ARGV3} NM=${ARGV4} STRIP=${ARGV5})
      set(tool_files ${ARGV3} ${ARGV4} ${ARGV5})
    endif()
    set(source ${PROJECT_SOURCE_DIR}/libbacktrace/testing/foreign_program)
    set(output ${PROJECT_BINARY_DIR}/foreign-programs/${name})
    if(NOT TARGET libbacktrace.foreign_program.test.${format})
      string(COMPARE EQUAL ${format} macho is_macho)
      string(COMPARE NOTEQUAL ${format} pecoff finds_data)
      libbacktrace_add_unit_test(libbacktrace/foreign_program.test.c VARIANT ${format} NO_TEST
        LIBRARY libbacktrace_format_${format}
        DEFINITIONS LIBBACKTRACE_TEST_IS_MACHO=${is_macho} LIBBACKTRACE_TEST_FINDS_DATA=${finds_data}
        SOURCES ${libbacktrace_object_file_sources})
    endif()
    add_custom_command(OUTPUT ${output}/programs
      COMMAND ${CMAKE_COMMAND} -E env ${tools}
        ${LIBBACKTRACE_SH} ${PROJECT_SOURCE_DIR}/tools/build_foreign_program.sh
        ${target} ${source} ${output}
      DEPENDS ${PROJECT_SOURCE_DIR}/tools/build_foreign_program.sh
        ${source}/main.c ${source}/second.c ${source}/inlined.h
        # An update of a tool keeps its path, but changes the programs.
        ${tool_files}
      COMMENT "Building the program for ${target}"
      VERBATIM)
    set(test libbacktrace.foreign_program.test.${format}.${name})
    add_custom_target(${test} ALL DEPENDS ${output}/programs)
    # Rationale: in the source of libbacktrace.foreign_program.test.${format}
    add_test(NAME ${test} COMMAND libbacktrace.foreign_program.test.${format} ${source} ${output}/programs
      ${PROJECT_SOURCE_DIR}/tests/data/foreign-program/${name}.txt)
    set_tests_properties(${test} PROPERTIES ${libbacktrace_test_properties})
  endfunction()

  if(LIBBACKTRACE_CLANG AND LIBBACKTRACE_LD64_LLD AND LIBBACKTRACE_LLVM_NM AND LIBBACKTRACE_LLVM_STRIP
      AND LIBBACKTRACE_LLVM_DSYMUTIL)
    cmake_path(GET LIBBACKTRACE_LD64_LLD PARENT_PATH libbacktrace_lld_directory)
    libbacktrace_add_foreign_program_test(x86_64-linux elf_64 x86_64-linux-gnu)
    libbacktrace_add_foreign_program_test(aarch64-linux elf_64 aarch64-linux-gnu)
    libbacktrace_add_foreign_program_test(riscv64-linux elf_64 riscv64-linux-gnu)
    libbacktrace_add_foreign_program_test(i686-linux elf_32 i686-linux-gnu)
    libbacktrace_add_foreign_program_test(armv7-linux elf_32 armv7a-linux-gnueabi)
    libbacktrace_add_foreign_program_test(x86_64-macos macho x86_64-apple-macos11)
    libbacktrace_add_foreign_program_test(arm64-macos macho arm64-apple-macos11)
    libbacktrace_add_foreign_program_test(x86_64-windows pecoff x86_64-w64-windows-gnu)
    libbacktrace_add_foreign_program_test(aarch64-windows pecoff aarch64-w64-windows-gnu)
    libbacktrace_add_foreign_program_test(i686-windows pecoff i686-w64-windows-gnu)
  endif()
  if(CMAKE_C_COMPILER_ID STREQUAL "GNU" AND LIBBACKTRACE_NM AND LIBBACKTRACE_STRIP)
    libbacktrace_add_foreign_program_test(gcc-linux elf_64 gcc:linux
      ${CMAKE_C_COMPILER} ${LIBBACKTRACE_NM} ${LIBBACKTRACE_STRIP})
  endif()
  if(LIBBACKTRACE_MINGW_GCC AND LIBBACKTRACE_MINGW_NM AND LIBBACKTRACE_MINGW_STRIP)
    libbacktrace_add_foreign_program_test(gcc-x86_64-windows pecoff gcc:x86_64-w64-mingw32
      ${LIBBACKTRACE_MINGW_GCC} ${LIBBACKTRACE_MINGW_NM} ${LIBBACKTRACE_MINGW_STRIP})
  endif()
endif()

# --- Platform configuration ---------------------------------------------------------
# private/platform_config.h is the one file that tests the compiler's and the
# platform's macros (PLAT-4). Its test compares the flags with what CMake
# found; the tests below it show that a mistake does not compile (PLAT-6).
if(CMAKE_C_BYTE_ORDER STREQUAL "BIG_ENDIAN")
  set(libbacktrace_expected_order ORDER_BIG)
else()
  set(libbacktrace_expected_order ORDER_LITTLE)
endif()
if(WIN32 OR CYGWIN)
  set(libbacktrace_expected_dos_paths 1)
else()
  set(libbacktrace_expected_dos_paths 0)
endif()
set(libbacktrace_platform_config ${PROJECT_SOURCE_DIR}/libbacktrace/private/platform_config)
libbacktrace_add_unit_test(libbacktrace/private/platform_config.test.c DEFINITIONS
  LIBBACKTRACE_TEST_EXPECTED_ORDER=${libbacktrace_expected_order}
  LIBBACKTRACE_TEST_EXPECTED_DOS_PATHS=${libbacktrace_expected_dos_paths})
set(libbacktrace_compile_check ${CMAKE_COMMAND}
  -DCOMPILER=${CMAKE_C_COMPILER} -DINCLUDE_DIR=${PROJECT_SOURCE_DIR})
set(libbacktrace_compile_check_script -P ${PROJECT_SOURCE_DIR}/cmake/libbacktrace-expect-compile-error.cmake)

# What is tested: a flag name that does not exist, read in #if.
# Success criteria: platform_config.test.c with the flag ORDER_LITTEL does
#   not compile, and the diagnostic is the preprocessor's (GCC: "missing
#   binary operator", Clang: the undefined LIBBACKTRACE_FLAG_ORDER_LITTEL).
# Why it matters: with #ifdef, a mistyped name is false and the code
#   silently takes the other branch (PLAT-5).
add_test(NAME libbacktrace.private.platform_config.unknown-flag
  COMMAND ${libbacktrace_compile_check}
    "-DOPTIONS=-DLIBBACKTRACE_TEST_EXPECTED_ORDER=ORDER_LITTEL -DLIBBACKTRACE_TEST_EXPECTED_DOS_PATHS=0"
    -DSOURCE=${libbacktrace_platform_config}.test.c
    "-DEXPECTED=missing binary operator|LIBBACKTRACE_FLAG_ORDER_LITTEL"
    ${libbacktrace_compile_check_script})

# What is tested: a file that reads a flag without including the header.
# Success criteria: platform_config_not_included.c does not compile, and the
#   diagnostic is the preprocessor's (GCC: "missing binary operator", Clang:
#   the undefined LIBBACKTRACE_IS).
# Why it matters: a forgotten include would otherwise make every flag false
#   in that file (PLAT-5).
add_test(NAME libbacktrace.private.platform_config.not-included
  COMMAND ${libbacktrace_compile_check}
    -DSOURCE=${libbacktrace_platform_config}_not_included.c
    "-DEXPECTED=missing binary operator|LIBBACKTRACE_IS"
    ${libbacktrace_compile_check_script})

# What is tested: the header with a compiler that it does not know, simulated
#   by removing the macro __GNUC__.
# Success criteria: platform_config.test.c does not compile, with the
#   header's own message "unsupported compiler".
# Why it matters: the code needs attributes and builtin functions of GCC and
#   Clang; another compiler must stop the build with a clear message (PLAT-4).
add_test(NAME libbacktrace.private.platform_config.unsupported-compiler
  COMMAND ${libbacktrace_compile_check}
    "-DOPTIONS=-U__GNUC__ -DLIBBACKTRACE_TEST_EXPECTED_ORDER=${libbacktrace_expected_order} -DLIBBACKTRACE_TEST_EXPECTED_DOS_PATHS=${libbacktrace_expected_dos_paths}"
    -DSOURCE=${libbacktrace_platform_config}.test.c
    "-DEXPECTED=unsupported compiler"
    ${libbacktrace_compile_check_script})

set_tests_properties(libbacktrace.private.platform_config.unknown-flag
  libbacktrace.private.platform_config.not-included libbacktrace.private.platform_config.unsupported-compiler
  PROPERTIES ${libbacktrace_test_properties})

# --- The program's own debug information ------------------------------------------------
# Only where the platform directory reads the format of the target: with
# another one, the library cannot read the test program.
if(NOT libbacktrace_platform_is_native)
  return()
endif()

foreach(variant IN ITEMS "" alloc)
  if(variant)
    set(library VARIANT ${variant} LIBRARY libbacktrace_${variant})
    set(o)
  else()
    set(library)
    set(o OPTIONS -O)
  endif()
  libbacktrace_add_unit_test(libbacktrace/backtrace.test.c ${library} ${o})
  # A function from a source file in another directory: a copy in the build
  # directory gives the line table a second directory.
  configure_file(libbacktrace/testing/fileline_other_directory.c
    ${PROJECT_BINARY_DIR}/generated/fileline_other_directory.c COPYONLY)
  libbacktrace_add_unit_test(libbacktrace/fileline.test.c ${library}
    SOURCES ${PROJECT_BINARY_DIR}/generated/fileline_other_directory.c)
  if(CMAKE_USE_PTHREADS_INIT)
    libbacktrace_add_unit_test(libbacktrace/threads.test.c ${library} LIBRARIES Threads::Threads)
  endif()
endforeach()
libbacktrace_add_unit_test(libbacktrace/moredata.test.c OPTIONS -O)
libbacktrace_add_unit_test(libbacktrace/print.test.c SOURCES ${libbacktrace_object_file_sources})
libbacktrace_add_unit_test(libbacktrace/publish.test.c SOURCES ${libbacktrace_object_file_sources})
if(HAVE_GETIPINFO AND NOT WIN32 AND NOT CYGWIN)
  # Signals of POSIX, and an unwinder that knows an interrupted frame.
  libbacktrace_add_unit_test(libbacktrace/signal.test.c)
endif()
libbacktrace_add_unit_test(libbacktrace/skip.test.c SOURCES ${libbacktrace_object_file_sources})
libbacktrace_add_unit_test(libbacktrace/skip.test.c VARIANT alloc
  LIBRARY libbacktrace_instrumented_alloc
  DEFINITIONS LIBBACKTRACE_TEST_FAILING_ALLOC
  SOURCES ${libbacktrace_object_file_sources})
libbacktrace_add_unit_test(libbacktrace/symtab.test.c OPTIONS -O)

libbacktrace_add_unit_test(libbacktrace/alloc.test.c LIBRARY libbacktrace_instrumented_alloc NO_TEST)
if(LIBBACKTRACE_SH)
  # What is tested: libbacktrace when an allocation fails.
  # Success criteria: for a sample of the allocations of a backtrace, each made
  #   to fail in a run of its own, the program ends without a crash
  #   (tools/run_alloc_test.sh, which chooses the sample).
  # Why it matters: backtraces are made when something is wrong already; out
  #   of memory must not turn into a crash or an endless loop.
  add_test(NAME libbacktrace.alloc.test COMMAND ${LIBBACKTRACE_SH}
    ${PROJECT_SOURCE_DIR}/tools/run_alloc_test.sh $<TARGET_FILE:libbacktrace.alloc.test>)
  set_tests_properties(libbacktrace.alloc.test PROPERTIES ${libbacktrace_test_properties})
endif()

if(LIBBACKTRACE_HAVE_DWARF5)
  libbacktrace_add_unit_test(libbacktrace/backtrace.test.c VARIANT dwarf5 OPTIONS -gdwarf-5)
  libbacktrace_add_unit_test(libbacktrace/backtrace.test.c VARIANT dwarf5-alloc
    LIBRARY libbacktrace_alloc OPTIONS -gdwarf-5)
endif()

# --- Debug information in another file ----------------------------------------------------
if(LIBBACKTRACE_SH AND LIBBACKTRACE_OBJCOPY AND NOT libbacktrace_platform STREQUAL "macho")
  foreach(kind IN ITEMS gnudebuglink gnudebuglinkfull)
    libbacktrace_add_processed_test(libbacktrace.backtrace.test ${kind})
    if(libbacktrace_platform STREQUAL "pecoff")
      # Not implemented for PE/COFF: upstream issue #173. The program must run
      # to its end and find no names, or report that there is no debug info;
      # WILL_FAIL would accept any failure, also that it does not start.
      set_tests_properties(libbacktrace.backtrace.test.${kind} PROPERTIES PASS_REGULAR_EXPRESSION
        "(missing file name or function name|no debug info in PE/COFF executable).*FAIL: backtrace_full inline skip 2 moredata")
    endif()
  endforeach()
endif()

# --- Loaded modules of Windows --------------------------------------------------------------
if(WIN32 AND libbacktrace_platform STREQUAL "pecoff")
  add_library(libbacktrace_loaded_module MODULE libbacktrace/testing/loaded_module.c)
  target_compile_options(libbacktrace_loaded_module PRIVATE -g)
  # The program has symbols, but no line numbers.
  libbacktrace_add_unit_test(libbacktrace/pecoff/pecoff_dll.test.c
    SOURCES ${libbacktrace_object_file_sources}
    DEFINITIONS LIBBACKTRACE_TEST_DLL="$<TARGET_FILE:libbacktrace_loaded_module>"
    LINK_OPTIONS LINKER:--strip-debug)
  add_dependencies(libbacktrace.pecoff.pecoff_dll.test libbacktrace_loaded_module)

  foreach(source IN ITEMS pecoff_follow pecoff_loader_lock)
    # The first test counts the allocations.
    if(source STREQUAL "pecoff_follow")
      set(library libbacktrace_instrumented_alloc)
    else()
      set(library libbacktrace)
    endif()
    libbacktrace_add_unit_test(libbacktrace/pecoff/${source}.test.c LIBRARY ${library}
      SOURCES ${libbacktrace_object_file_sources}
      DEFINITIONS LIBBACKTRACE_TEST_DLL="$<TARGET_FILE:libbacktrace_loaded_module>")
    add_dependencies(libbacktrace.pecoff.${source}.test libbacktrace_loaded_module)
  endforeach()

  # A plugin with its own copy of the library.
  add_library(libbacktrace_plugin MODULE libbacktrace/testing/plugin.c)
  target_link_libraries(libbacktrace_plugin PRIVATE libbacktrace)
  libbacktrace_add_unit_test(libbacktrace/pecoff/pecoff_unload.test.c
    SOURCES ${libbacktrace_object_file_sources}
    DEFINITIONS LIBBACKTRACE_TEST_DLL="$<TARGET_FILE:libbacktrace_loaded_module>"
      LIBBACKTRACE_TEST_PLUGIN="$<TARGET_FILE:libbacktrace_plugin>")
  add_dependencies(libbacktrace.pecoff.pecoff_unload.test libbacktrace_loaded_module libbacktrace_plugin)
endif()

# --- Loaded modules of macOS ----------------------------------------------------------------
if(APPLE AND libbacktrace_platform STREQUAL "macho" AND CMAKE_C_COMPILER_ID STREQUAL "AppleClang"
    AND NOT CMAKE_OSX_ARCHITECTURES)
  # The variants of a processor that one file can have.
  if(CMAKE_SYSTEM_PROCESSOR STREQUAL "arm64")
    set(libbacktrace_architectures arm64 arm64e)
  else()
    set(libbacktrace_architectures x86_64 x86_64h)
  endif()
  add_library(libbacktrace_universal_module SHARED libbacktrace/testing/universal_module.c)
  set_target_properties(libbacktrace_universal_module PROPERTIES
    OSX_ARCHITECTURES "${libbacktrace_architectures}")
  libbacktrace_add_unit_test(libbacktrace/macho/macho_universal.test.c
    SOURCES ${libbacktrace_object_file_sources}
    DEFINITIONS LIBBACKTRACE_TEST_MODULE="$<TARGET_FILE:libbacktrace_universal_module>")
  add_dependencies(libbacktrace.macho.macho_universal.test libbacktrace_universal_module)
endif()

if(NOT libbacktrace_platform STREQUAL "elf")
  return()
endif()

# --- ELF only -------------------------------------------------------------------------------
if(LIBBACKTRACE_HAVE_LTO)
  libbacktrace_add_unit_test(libbacktrace/backtrace.test.c VARIANT lto OPTIONS -O -flto LINK_OPTIONS -flto)
endif()

# 64-bit DWARF: with GCC, the line tables come from the assembler, which writes
# them in the 32-bit format.
if(LIBBACKTRACE_HAVE_DWARF5 AND LIBBACKTRACE_HAVE_DWARF64)
  libbacktrace_add_unit_test(libbacktrace/backtrace.test.c VARIANT dwarf64
    OPTIONS -gdwarf-5 -gdwarf64)
endif()

# Compressed debug sections.
foreach(format IN LISTS libbacktrace_compressions)
  string(MAKE_C_IDENTIFIER LIBBACKTRACE_LINKER_COMPRESSES_${format} supported)
  if(${supported})
    libbacktrace_add_unit_test(libbacktrace/backtrace.test.c VARIANT ${format}
      LINK_OPTIONS LINKER:--compress-debug-sections=${format})
    libbacktrace_add_unit_test(libbacktrace/backtrace.test.c VARIANT ${format}-alloc
      LIBRARY libbacktrace_alloc LINK_OPTIONS LINKER:--compress-debug-sections=${format})
  endif()
endforeach()

if(NOT LIBBACKTRACE_SH OR NOT LIBBACKTRACE_OBJCOPY)
  return()
endif()

# A program without debug information; linked statically, so that no shared
# library has any either.
cmake_push_check_state(RESET)
set(CMAKE_REQUIRED_LINK_OPTIONS -static)
check_c_source_compiles("int main(void) { return 0; }" LIBBACKTRACE_LINKS_STATICALLY)
cmake_pop_check_state()
libbacktrace_add_unit_test(libbacktrace/stripped.test.c NO_TEST OPTIONS -O
  LINK_OPTIONS $<$<BOOL:${LIBBACKTRACE_LINKS_STATICALLY}>:-static>)
libbacktrace_add_processed_test(libbacktrace.stripped.test stripped)

if(LIBBACKTRACE_DWZ)
  libbacktrace_add_processed_test(libbacktrace.backtrace.test dwz)
  libbacktrace_add_processed_test(libbacktrace.backtrace.test dwz-gnudebuglink)
endif()
if(LIBBACKTRACE_XZ AND LIBBACKTRACE_NM)
  libbacktrace_add_processed_test(libbacktrace.symtab.test minidebug)
endif()

# Debug files found by build ID, in a directory of the build tree.
if(LIBBACKTRACE_HAVE_BUILD_ID AND LIBBACKTRACE_READELF)
  libbacktrace_add_variant(elf_for_test ${libbacktrace_unwind_sources} libbacktrace/elf/elf.c
    ${libbacktrace_view_sources} ${libbacktrace_alloc_sources})
  target_compile_definitions(libbacktrace_elf_for_test PRIVATE
    SYSTEM_BUILD_ID_DIR="${libbacktrace_test_build_id_dir}")
  # A program and a build ID of its own per kind: equal programs would get
  # the same ID and overwrite each other's debug file.
  foreach(kind IN ITEMS buildid buildidfull)
    string(SHA1 build_id ${kind})
    set(build_id_option LINKER:--build-id=0x${build_id})
    libbacktrace_add_unit_test(libbacktrace/backtrace.test.c VARIANT ${kind}-input NO_TEST
      LIBRARY libbacktrace_elf_for_test LINK_OPTIONS ${build_id_option})
    libbacktrace_add_processed_test(libbacktrace.backtrace.test.${kind}-input ${kind})
    if(LIBBACKTRACE_DWZ)
      string(SHA1 build_id dwz-${kind})
      set(build_id_option LINKER:--build-id=0x${build_id})
      libbacktrace_add_unit_test(libbacktrace/backtrace.test.c VARIANT dwz-${kind}-input NO_TEST
        LIBRARY libbacktrace_elf_for_test LINK_OPTIONS ${build_id_option})
      libbacktrace_add_processed_test(libbacktrace.backtrace.test.dwz-${kind}-input dwz-${kind})
    endif()
  endforeach()
  if(LIBBACKTRACE_XZ AND LIBBACKTRACE_NM)
    string(SHA1 build_id minidebug2)
    libbacktrace_add_unit_test(libbacktrace/symtab.test.c VARIANT minidebug2-input NO_TEST OPTIONS -O
      LIBRARY libbacktrace_elf_for_test LINK_OPTIONS LINKER:--build-id=0x${build_id})
    libbacktrace_add_processed_test(libbacktrace.symtab.test.minidebug2-input minidebug2)
  endif()
endif()
