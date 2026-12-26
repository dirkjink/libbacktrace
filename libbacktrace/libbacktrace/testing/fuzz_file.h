// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <stddef.h>
#include <stdint.h>

// Looks an address up in a file with arbitrary bytes, with the public functions
// and a state for a single file: the first 8 bytes of DATA are the address,
// with the lowest first, and the others are the file. Ends the program if the
// state leaves memory behind when it is freed.
extern void fuzz_file(const uint8_t *data, size_t size);
