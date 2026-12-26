// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// What elf/elf_decompress.c offers to the reader of ELF files.

#pragma once

#include <libbacktrace/backtrace.h>

#include <stddef.h>
#include <stdint.h>

// Compute the CRC-32 of BUF/LEN, going on from CRC, which is 0 at the start.
// .gnu_debuglink files and the LZMA format use this one.

extern uint32_t backtrace_crc32(uint32_t crc, const unsigned char *buf,
                                size_t len);

// Decompress a zlib or a zstd stream to UNCOMPRESSED, which must have exactly
// UNCOMPRESSED_SIZE bytes.  Returns 1 on success, 0 on failure.  Only a lack of
// memory is reported.

extern int backtrace_uncompress_zlib(struct backtrace_state *state,
                                     const unsigned char *compressed,
                                     size_t compressed_size,
                                     backtrace_error_callback error_callback,
                                     void *data, unsigned char *uncompressed,
                                     size_t uncompressed_size);

extern int backtrace_uncompress_zstd(struct backtrace_state *state,
                                     const unsigned char *compressed,
                                     size_t compressed_size,
                                     backtrace_error_callback error_callback,
                                     void *data, unsigned char *uncompressed,
                                     size_t uncompressed_size);

// Decompress a section in the old format, which the linker option
// --compress-debug-sections=zlib-gnu writes.  Returns 0 only if memory cannot
// be allocated, and 1 otherwise.  *UNCOMPRESSED is then NULL if the data cannot
// be decompressed; if not, the caller owns that buffer.

extern int backtrace_uncompress_zdebug(struct backtrace_state *state,
                                       const unsigned char *compressed,
                                       size_t compressed_size,
                                       backtrace_error_callback error_callback,
                                       void *data, unsigned char **uncompressed,
                                       size_t *uncompressed_size);

// Decompress an xz file, the content of .gnu_debugdata.  Returns 1 on success;
// *UNCOMPRESSED is then a buffer that the caller owns, or NULL if the file is
// empty.  Returns 0 on failure.  Only a lack of memory is reported.

extern int backtrace_uncompress_lzma(struct backtrace_state *state,
                                     const unsigned char *compressed,
                                     size_t compressed_size,
                                     backtrace_error_callback error_callback,
                                     void *data, unsigned char **uncompressed,
                                     size_t *uncompressed_size);
