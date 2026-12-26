// SPDX-FileCopyrightText: 2022-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

// Test for libstacktrail zstd code.

#include <libstacktrail/private/config.h>

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef HAVE_ZSTD
#  include <zstd.h>
#endif

#include <libstacktrail/private/elf_decompress.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/testing/compressed_sample.h>
#include <libstacktrail/testing/testlib.h>

// Some tests for the local zstd inflation code.

static const struct compressed_sample tests[] = {
    {
        // Its Huffman weights are a stream of two bytes, shorter than the four
        // bytes that the decoder reads at once.
        "short weights",
        "3203003300031321032033100233203032023000000133000010330303033012"
        "0300002120000030033030303303202300200302320001330202023033333300"
        "0300011202013001103003000312000233330231022310330010333033300103"
        "3030300030202030033003233023332300000002130302220102230302320312"
        "2310330330200020033220232120310030301013323303213120233032332030"
        "0200231000330133010333010303230333032002220223022033100112200233"
        "0020302320203102000220003312330123300133333330012000312303000030"
        "3302201002223303322020000303333133302230303313030002300330032203"
        "0320000031003030313203032330000031033201023003003",
        0,
        "\x28\xb5\x2f\xfd\x60\x31\x01\xa5\x04\x00\x16\x23\x24\x06\xf0\x19"
        "\x03\x52\x7a\x0c\x20\x00\x21\x00\x23\x00\x61\x06\x78\xaf\xaa\x65"
        "\x66\xe1\x29\x3b\x97\x69\x6d\xeb\x7e\x90\x6f\xb0\xb6\x15\x5f\xf8"
        "\xcb\xb4\xa9\x8c\x9a\x22\xa1\xd7\x4d\x01\x48\x99\xd4\x79\xd6\x8a"
        "\x12\x34\x65\x4b\x62\x92\x0d\xf9\x97\x2a\x2b\x5d\x37\xb3\xb7\x15"
        "\x57\xab\xb8\xa2\x24\xca\xaa\x3c\xe8\x5d\xe0\xe1\x0a\x56\x50\x4f"
        "\x9e\x68\xa6\x6c\xae\x9c\x00\xa3\x26\x4b\x26\x39\xad\x96\x16\xab"
        "\x58\x58\x47\x39\x37\x95\x56\x06\x21\xad\x14\x62\x1b\x4d\xdd\x25"
        "\xa6\xa2\x5f\x69\x13\xda\x46\x3f\x6d\xd2\x75\x79\x43\x6d\xc9\x0a"
        "\x55\xfb\x4c\x6a\x25\x19\x93\xb5\x6f\x41\x0f\xae\xaa\x00",
        158,
    },
    {
        "empty",
        "",
        0,
        "\x28\xb5\x2f\xfd\x24\x00\x01\x00\x00\x99\xe9\xd8\x51",
        13,
    },
    {
        "hello",
        "hello, world\n",
        0,
        ("\x28\xb5\x2f\xfd\x24\x0d\x69\x00\x00\x68\x65\x6c\x6c\x6f\x2c\x20"
         "\x77\x6f\x72\x6c\x64\x0a\x4c\x1f\xf9\xf1"),
        26,
    },
    {
        "goodbye",
        "goodbye, world",
        0,
        ("\x28\xb5\x2f\xfd\x24\x0e\x71\x00\x00\x67\x6f\x6f\x64\x62\x79\x65"
         "\x2c\x20\x77\x6f\x72\x6c\x64\x61\x7b\x4b\x83"),
        27,
    },
    {
        "ranges",
        ("\xcc\x11\x00\x00\x00\x00\x00\x00\xd5\x13\x00\x00\x00\x00\x00\x00"
         "\x1c\x14\x00\x00\x00\x00\x00\x00\x72\x14\x00\x00\x00\x00\x00\x00"
         "\x9d\x14\x00\x00\x00\x00\x00\x00\xd5\x14\x00\x00\x00\x00\x00\x00"
         "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
         "\xfb\x12\x00\x00\x00\x00\x00\x00\x09\x13\x00\x00\x00\x00\x00\x00"
         "\x0c\x13\x00\x00\x00\x00\x00\x00\xcb\x13\x00\x00\x00\x00\x00\x00"
         "\x29\x14\x00\x00\x00\x00\x00\x00\x4e\x14\x00\x00\x00\x00\x00\x00"
         "\x9d\x14\x00\x00\x00\x00\x00\x00\xd5\x14\x00\x00\x00\x00\x00\x00"
         "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
         "\xfb\x12\x00\x00\x00\x00\x00\x00\x09\x13\x00\x00\x00\x00\x00\x00"
         "\x67\x13\x00\x00\x00\x00\x00\x00\xcb\x13\x00\x00\x00\x00\x00\x00"
         "\x9d\x14\x00\x00\x00\x00\x00\x00\xd5\x14\x00\x00\x00\x00\x00\x00"
         "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
         "\x5f\x0b\x00\x00\x00\x00\x00\x00\x6c\x0b\x00\x00\x00\x00\x00\x00"
         "\x7d\x0b\x00\x00\x00\x00\x00\x00\x7e\x0c\x00\x00\x00\x00\x00\x00"
         "\x38\x0f\x00\x00\x00\x00\x00\x00\x5c\x0f\x00\x00\x00\x00\x00\x00"
         "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
         "\x83\x0c\x00\x00\x00\x00\x00\x00\xfa\x0c\x00\x00\x00\x00\x00\x00"
         "\xfd\x0d\x00\x00\x00\x00\x00\x00\xef\x0e\x00\x00\x00\x00\x00\x00"
         "\x14\x0f\x00\x00\x00\x00\x00\x00\x38\x0f\x00\x00\x00\x00\x00\x00"
         "\x9f\x0f\x00\x00\x00\x00\x00\x00\xac\x0f\x00\x00\x00\x00\x00\x00"
         "\xdb\x0f\x00\x00\x00\x00\x00\x00\xff\x0f\x00\x00\x00\x00\x00\x00"
         "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
         "\xfd\x0d\x00\x00\x00\x00\x00\x00\xd8\x0e\x00\x00\x00\x00\x00\x00"
         "\x9f\x0f\x00\x00\x00\x00\x00\x00\xac\x0f\x00\x00\x00\x00\x00\x00"
         "\xdb\x0f\x00\x00\x00\x00\x00\x00\xff\x0f\x00\x00\x00\x00\x00\x00"
         "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
         "\xfa\x0c\x00\x00\x00\x00\x00\x00\xea\x0d\x00\x00\x00\x00\x00\x00"
         "\xef\x0e\x00\x00\x00\x00\x00\x00\x14\x0f\x00\x00\x00\x00\x00\x00"
         "\x5c\x0f\x00\x00\x00\x00\x00\x00\x9f\x0f\x00\x00\x00\x00\x00\x00"
         "\xac\x0f\x00\x00\x00\x00\x00\x00\xdb\x0f\x00\x00\x00\x00\x00\x00"
         "\xff\x0f\x00\x00\x00\x00\x00\x00\x2c\x10\x00\x00\x00\x00\x00\x00"
         "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
         "\x60\x11\x00\x00\x00\x00\x00\x00\xd1\x16\x00\x00\x00\x00\x00\x00"
         "\x40\x0b\x00\x00\x00\x00\x00\x00\x2c\x10\x00\x00\x00\x00\x00\x00"
         "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
         "\x7a\x00\x00\x00\x00\x00\x00\x00\xb6\x00\x00\x00\x00\x00\x00\x00"
         "\x9f\x01\x00\x00\x00\x00\x00\x00\xa7\x01\x00\x00\x00\x00\x00\x00"
         "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
         "\x7a\x00\x00\x00\x00\x00\x00\x00\xa9\x00\x00\x00\x00\x00\x00\x00"
         "\x9f\x01\x00\x00\x00\x00\x00\x00\xa7\x01\x00\x00\x00\x00\x00\x00"
         "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"),
        672,
        ("\x28\xb5\x2f\xfd\x64\xa0\x01\x2d\x05\x00\xc4\x04\xcc\x11\x00\xd5"
         "\x13\x00\x1c\x14\x00\x72\x9d\xd5\xfb\x12\x00\x09\x0c\x13\xcb\x13"
         "\x29\x4e\x67\x5f\x0b\x6c\x0b\x7d\x0b\x7e\x0c\x38\x0f\x5c\x0f\x83"
         "\x0c\xfa\x0c\xfd\x0d\xef\x0e\x14\x38\x9f\x0f\xac\x0f\xdb\x0f\xff"
         "\x0f\xd8\x9f\xac\xdb\xff\xea\x5c\x2c\x10\x60\xd1\x16\x40\x0b\x7a"
         "\x00\xb6\x00\x9f\x01\xa7\x01\xa9\x36\x20\xa0\x83\x14\x34\x63\x4a"
         "\x21\x70\x8c\x07\x46\x03\x4e\x10\x62\x3c\x06\x4e\xc8\x8c\xb0\x32"
         "\x2a\x59\xad\xb2\xf1\x02\x82\x7c\x33\xcb\x92\x6f\x32\x4f\x9b\xb0"
         "\xa2\x30\xf0\xc0\x06\x1e\x98\x99\x2c\x06\x1e\xd8\xc0\x03\x56\xd8"
         "\xc0\x03\x0f\x6c\xe0\x01\xf1\xf0\xee\x9a\xc6\xc8\x97\x99\xd1\x6c"
         "\xb4\x21\x45\x3b\x10\xe4\x7b\x99\x4d\x8a\x36\x64\x5c\x77\x08\x02"
         "\xcb\xe0\xce"),
        179,
    },
    {
        "window-descriptor",
        "hello, world\n",
        0,
        ("\x28\xb5\x2f\xfd"
         "\x04"  // no Single_Segment_flag; Frame_Content_Size_flag = 0
         "\x00"  // Window_Descriptor
         "\x69\x00\x00"
         "\x68\x65\x6c\x6c\x6f\x2c\x20\x77\x6f\x72\x6c\x64\x0a"
         "\x4c\x1f\xf9\xf1"),
        26,
    },
    {
        "window-descriptor-and-content-size",
        "hello, world\n",
        0,
        ("\x28\xb5\x2f\xfd"
         "\x84"  // no Single_Segment_flag; Frame_Content_Size_flag = 2
         "\x00"  // Window_Descriptor
         "\x0d\x00\x00\x00"  // Frame_Content_Size
         "\x69\x00\x00"
         "\x68\x65\x6c\x6c\x6f\x2c\x20\x77\x6f\x72\x6c\x64\x0a"
         "\x4c\x1f\xf9\xf1"),
        30,
    },
    {
        // The last table and the bits behind it take three bytes, fewer than
        // the reader takes at once.
        "short table at end",
        "abcabcd",
        0,
        ("\x28\xb5\x2f\xfd\x20\x07\x65\x00\x00\x20\x61\x62\x63\x64\x01\x58"
         "\x03\x02\x10\x3f\x82"),
        21,
    },
    {
        "rle-sequence-tables",
        "AAAA",
        0,
        ("\x28\xb5\x2f\xfd"
         "\x20"          // Single_Segment_flag; Frame_Content_Size_flag = 0
         "\x04"          // Frame_Content_Size
         "\x45\x00\x00"  // Last_Block, Compressed_Block, size 8
         "\x08"          // Raw_Literals_Block, Regenerated_Size 1
         "A"
         "\x01"    // Number_of_Sequences
         "\x54"    // RLE literals length, offset, and match length tables
         "\x01"    // literal length code: 1
         "\x00"    // offset code: repeat offset 1
         "\x00"    // match length code: 3
         "\x01"),  // bitstream end marker
        17,
    },
    {
        // Offsets 8, 7, 6 and again 8: without literals, the value 2 means the
        // third last offset, and 3 the last one minus 1.
        "repeated offset minus one",
        "abcdefghabcefgabcbce",
        0,
        ("\x28\xb5\x2f\xfd"
         "\x20"          // Single_Segment_flag; Frame_Content_Size_flag = 0
         "\x14"          // Frame_Content_Size
         "\x40\x00\x00"  // Raw_Block, size 8
         "abcdefgh"
         "\x3d\x00\x00"  // Last_Block, Compressed_Block, size 7
         "\x00"          // Raw_Literals_Block, Regenerated_Size 0
         "\x04"          // Number_of_Sequences
         "\x54"          // RLE literals length, offset, and match length tables
         "\x00"          // literal length code: 0
         "\x01"          // offset code: 2 or 3, with one bit for each
         "\x00"          // match length code: 3
         "\x16"),        // end marker, then the bits 0, 1, 1, 0
        27,
    },
    {
        // Tables for all three codes, with runs of unused codes in between, and
        // long literals with one Huffman stream.
        "own sequence tables",
        ("202300222012300230102131111223301300000130002221032131220323"
         "000130313213122032300013031320303122213001311001110310033202"
         "002120322231202001322300200123320313031100030012202200203231"
         "103321303223310202333312000130331212010330130000013000222103"
         "21312203230001303130232012130223111321"),
        0,
        ("\x28\xb5\x2f\xfd\x60\x16\x00\xcc\x01\x00\xc2\x84\x06\x05\xf0\x0d"
         "\x39\x31\x06\x07\x62\x6b\x82\xf8\xd0\x54\x50\xd3\xa3\x93\xca\xf1"
         "\x5a\x75\x12\x87\x0a\x8b\x01\x0b\x20\x10\x22\x4c\x1f\x2b\xc1\x26"
         "\xae\x1e\xa1\x83\x6b\x1f\x57\x0b\x52\x23\x21\x2b\xb5\x41\x5c\x81"
         "\x42\x98\x03\x45\x02\x00\xe8\x32\x30\x31\x30\x30\x30\x32\x32\x30"
         "\x32\x33\x33\x31\x30\x33\x33\x33\x31\x30\x32\x33\x32\x33\x31\x31"
         "\x31\x33\x32\x31\x12\xa8\x20\xab\x76\x10\x1c\x81\x52\x7b\x10\xc8"
         "\x5d\xff\xff\x37\x04\x08\x68\x0d\x36\xf2\x1e\x03\xb0\xca\x36\x16"
         "\x6c\x5b\xe9\x54\x2f\x11\x76\x59\x50\x18\xfd\x04\x14\x4f"),
        142,
    },
    {
        // A code for the literal length that covers several lengths.
        "long literal run",
        ("shteoeoseososeseeteeoseoseoseoseeoseseosesa sesa eeossa eose"
         "seeosesa sesa eeossa eohtee eaeseeteeoa eeeoseoa eeeossrsose"
         "seetseoseoseoseeoseseosesa sesa eeossa eoseserosesseslseee e"
         "aeseeeteeoa eeeoseoa eeeossrsoseseetseoseoseeoseseaseeeoesle"
         "sa sesa eeossa eoseserosesseslseee eaeseatsa eeossa eoseseeo"
         "seeaeseeeseoeoseetsa s esa a ntn sesa eese eoseseeoseeaeseee"),
        0,
        ("\x28\xb5\x2f\xfd\x60\x68\x00\x8c\x02\x00\xa4\x02\x73\x68\x74\x65"
         "\x6f\x65\x6f\x73\x65\x6f\x73\x6f\x73\x65\x73\x65\x65\x74\x65\x73"
         "\x61\x20\x68\x74\x65\x65\x20\x65\x61\x73\x72\x72\x73\x65\x73\x6c"
         "\x73\x65\x65\x65\x20\x65\x10\x80\x70\xb7\xe5\x7a\x07\x10\xa4\x06"
         "\x94\x36\x10\x96\x0c\xba\x67\x21\x84\xdf\x3c\x69\x54\x58\xc5\x6a"
         "\x9a\xa3\x34\x2c\xb2\x0b\x75\xd9\xc6\x30\x53\xa5\x01\x00\x90\x61"
         "\x6f\x65\x73\x6c\x61\x74\x73\x65\x73\x20\x61\x20\x6e\x74\x6e\x73"
         "\x65\x0c\x20\x10\xee\x64\x1e\xd6\xe3\x0e\x69\xc9\xc0\x73\x81\xd9"
         "\x1c\xe2\x27\x03\xef\x34\x36\x0e\x44\xd9\x23\x86\xf0\x29\xe0\x09"
         "\x11\x08"),
        146,
    },
    {
        // Two blocks; the second one has a Treeless_Literals_Block.
        "literals with the previous Huffman table",
        ("010131101331331100333311010033003333300033333300032131330303"
         "300333010131012003213133030330033301013101233111330323110133"),
        0,
        ("\x28\xb5\x2f\xfd\x20\x78\xc4\x00\x00\xc2\x03\x05\x05\xf0\x39\x52"
         "\x7a\x0c\xdb\x88\xac\xfe\xea\xd7\x85\x80\x2f\x60\x8c\x80\x08\x05"
         "\x00\x85\x00\x00\x03\x02\x02\x23\x60\x36\x80\x83\x10\xa1\xd7\x01"
         "\x00\xcf\xcc\x3a"),
        52,
    },
    {
        // Three blocks; the last one has Repeat_Mode for the literal lengths.
        "sequences with the previous table",
        ("eeteoeeteoeeteoeeteeteeteerteoeteeetoeeteoeeteoeeteeteeteteo"
         "eeteteteooeeteoeeeoeteeetoeeteoeeteoeteoeooeoeooeeteooeeaeoe"
         "eetoeeteetteoeoeooeooeeaeoeeetoeeteetto toeeteoeooeeaeoeeeto"
         "eeteetto toeeteteoeee eteeoeteeeteetoeeteeeoeooeooeeaeoeeeto"
         "eeteetto toeeteoeooeeaeoteoeeeetteoeoeooeooeeaeoeeetoeet"),
        0,
        ("\x28\xb5\x2f\xfd\x60\x28\x00\xbc\x01\x00\x90\x65\x65\x74\x65\x6f"
         "\x72\x74\x65\x65\x65\x74\x6f\x6f\x61\x65\x74\x74\x65\x0f\xa0\x30"
         "\x6d\x61\x07\x30\x02\x06\xe1\x03\xae\x40\x30\x4b\x34\x77\x5f\xb9"
         "\x81\xb9\x01\x3a\xfd\x3f\x2e\x00\x19\x06\x1f\xa1\xb5\xac\x90\x57"
         "\x0b\xdd\x00\x00\x18\x6f\x20\x20\x0a\xc0\x11\xb3\x48\x60\x72\x01"
         "\x42\x5a\x0c\x4c\x06\x96\x1f\x86\x40\xc3\x3f\xe1\x71\x78\x8a"),
        95,
    },
    {
        "all tables repeated",
        "AAAABBBB",
        0,
        ("\x28\xb5\x2f\xfd\x20\x08\x44\x00\x00\x08\x41\x01\x54\x01\x00\x00"
         "\x01\x2d\x00\x00\x08\x42\x01\xfc\x01"),
        25,
    },
    {
        "less than one",
        "AAAAA",
        0,
        ("\x28\xb5\x2f\xfd\x20\x05\x4d\x00\x00\x08\x41\x01\x58\x01\x00\xe0"
         "\x03\x3f"),
        18,
    },
    {
        "RLE",
        "yyyyyzzz",
        0,
        ("\x28\xb5\x2f\xfd\x20\x08\x1c\x00\x00\x29\x79\x00\x1b\x00\x00\x7a"),
        16,
    },
    {
        "content size of 8 bytes",
        "hello, world\n",
        0,
        ("\x28\xb5\x2f\xfd\xe0\x0d\x00\x00\x00\x00\x00\x00\x00\x69\x00\x00"
         "\x68\x65\x6c\x6c\x6f\x2c\x20\x77\x6f\x72\x6c\x64\x0a"),
        29,
    },
};

// Uncompress TEST from a buffer that is OFFSET bytes away from an aligned one:
// the decoder reads aligned words.

static void test_sample(struct stacktrail_state *state,
                        const struct compressed_sample *test, size_t offset) {
  const size_t length = sample_length(test);
  // The exact size, so that the address sanitizer notices a read beyond it.
  unsigned char *compressed = malloc(offset + test->compressed_len);
  unsigned char *uncompressed = malloc(length + 1);
  char name[64];

  assert(compressed != NULL && uncompressed != NULL);
  memcpy(compressed + offset, test->compressed, test->compressed_len);
  (void)snprintf(name, sizeof name, "uncompress %s at offset %zu", test->name,
                 offset);
  check_that(name, stacktrail_uncompress_zstd(
                       state, compressed + offset, test->compressed_len,
                       error_callback_create, NULL, uncompressed, length) &&
                       sample_matches(test, uncompressed, length));
  free(compressed);
  free(uncompressed);
}

// Uncompress the first SIZE bytes of TEST with the bits MASK of byte INDEX
// changed. The copy has the exact size, so that the address sanitizer notices
// a read beyond it. Return 0 for a wrong result: the frame says how long
// it is, but has no checksum that the decoder reads, so other data is not
// wrong.

static int test_damaged(struct stacktrail_state *state,
                        const struct compressed_sample *test, size_t size,
                        size_t index, unsigned char mask) {
  const size_t length = sample_length(test);
  unsigned char *copy = malloc(size == 0 ? 1 : size);
  unsigned char *uncompressed = malloc(length == 0 ? 1 : length);
  int right;

  assert(copy != NULL && uncompressed != NULL);
  memcpy(copy, test->compressed, size);
  if (index < size) {
    copy[index] ^= mask;
  }
  right = !stacktrail_uncompress_zstd(state, copy, size, ignore_error, NULL,
                                      uncompressed, length) ||
          size == test->compressed_len || length == 0;
  free(uncompressed);
  free(copy);
  return right;
}

// The size of the blocks that the tests build, and their buffers.
enum { BUILT_MAX = 120000 };

static unsigned char built[BUILT_MAX + 64];
static size_t built_size;

// Append VALUE with WIDTH bytes in little-endian order to the built frame.
static void append(size_t value, size_t width) {
  for (size_t i = 0; i < width; ++i) {
    built[built_size] = (unsigned char)(value >> (8 * i));
    ++built_size;
  }
}

// Start a frame that has CONTENT_SIZE bytes in the end.
static void start_frame(size_t content_size) {
  built_size = 0;
  append(0xfd2fb528, 4);
  append(0xa0, 1);  // Single_Segment_flag; Frame_Content_Size_flag = 2
  append(content_size, 4);
}

// Append the header of a Compressed_Block of SIZE bytes.
static void append_block_header(size_t size, int is_last) {
  append((size << 3) | (2 << 1) | (size_t)is_last, 3);
}

// Uncompress the built frame and compare it with the SIZE bytes at EXPECTED.
static void check_built(struct stacktrail_state *state, const char *what,
                        size_t count, const unsigned char *expected,
                        size_t size) {
  // The exact sizes, so that the address sanitizer notices an access beyond.
  unsigned char *compressed = malloc(built_size);
  unsigned char *uncompressed = malloc(size);
  char name[64];

  assert(compressed != NULL && uncompressed != NULL);
  memcpy(compressed, built, built_size);
  (void)snprintf(name, sizeof name, "%zu %s", count, what);
  check_that(name, stacktrail_uncompress_zstd(state, compressed, built_size,
                                              error_callback_create, NULL,
                                              uncompressed, size) &&
                       memcmp(uncompressed, expected, size) == 0);
  free(compressed);
  free(uncompressed);
}

// A block with COUNT sequences, a number that takes NUMBER_WIDTH bytes. Each
// one copies three bytes from the third last offset, so 8, 4 and 1 in turn.
static void test_sequences(struct stacktrail_state *state, size_t count,
                           size_t number_width) {
  enum { START = 8 };
  static const size_t offsets[] = {8, 4, 1};
  static unsigned char expected[BUILT_MAX];
  const size_t size = START + (3 * count);

  assert(size <= BUILT_MAX);
  start_frame(size);
  append(START << 3, 3);  // Raw_Block
  memcpy(expected, "abcdefgh", START);
  memcpy(built + built_size, expected, START);
  built_size += START;

  append_block_header(1 + number_width + 4 + (count / 8) + 1, 1);
  append(0, 1);  // Raw_Literals_Block, Regenerated_Size 0
  // Number_of_Sequences
  if (number_width == 1) {
    append(count, 1);
  } else if (number_width == 2) {
    append((count >> 8) + 0x80, 1);
    append(count & 0xff, 1);
  } else {
    append(0xff, 1);
    append(count - 0x7f00, 2);
  }
  append(0x54, 1);  // RLE literals length, offset, match length tables
  append(0x000100, 3);
  // One bit for each sequence, all 0, and the end marker above them.
  memset(built + built_size, 0, count / 8);
  built_size += count / 8;
  append((size_t)1 << (count % 8), 1);

  for (size_t i = START; i < size; ++i) {
    expected[i] = expected[i - offsets[((i - START) / 3) % 3]];
  }
  check_built(state, "sequences", count, expected, size);
}

// The literals of the tests below, each one 0 or 1.
static unsigned char literal(size_t index) {
  return (index % 3 == 0) ^ (index % 7 < 3);
}

// Append the COUNT literals from START as a Huffman stream, one bit for each.
// The first one is below the end marker in the last byte.
static void append_stream(size_t start, size_t count) {
  memset(built + built_size, 0, (count / 8) + 1);
  built[built_size + (count / 8)] = (unsigned char)(1U << (count % 8));
  for (size_t i = 0; i < count; ++i) {
    const size_t bit = count - 1 - i;

    built[built_size + (bit / 8)] |=
        (unsigned char)(literal(start + i) << (bit % 8));
  }
  built_size += (count / 8) + 1;
}

// Append a block without sequences of the COUNT literals from START, which has
// STREAMS Huffman streams. It has the table itself or, if IS_TREELESS, uses the
// one of the block before. SIZE_FORMAT is that of the literals header.
static void append_huffman_block(size_t start, size_t count, size_t size_format,
                                 int is_treeless, int is_last) {
  const size_t streams = size_format == 0 ? 1 : 4;
  // The bits of a size.
  static const size_t widths[] = {10, 10, 14, 18};
  const size_t width = widths[size_format];
  const size_t header_size = (4 + (2 * width)) / 8;
  const size_t part = (count + streams - 1) / streams;
  const size_t last_part = count - (part * (streams - 1));
  const size_t part_size = (part / 8) + 1;
  const size_t compressed_size =
      (is_treeless ? 0U : 2U) + (streams == 1 ? 0U : 6U) +
      (part_size * (streams - 1)) + (last_part / 8) + 1;
  const uint64_t header = (is_treeless ? 3U : 2U) | (size_format << 2) |
                          ((uint64_t)count << 4) |
                          ((uint64_t)compressed_size << (4 + width));

  append_block_header(header_size + compressed_size + 1, is_last);
  append((size_t)(header & 0xffff), 2);
  append((size_t)(header >> 16), header_size - 2);
  if (!is_treeless) {
    append(0x1080, 2);  // Direct weights: 1 for the 0, and so 1 for the 1
  }
  if (streams == 4) {
    append(part_size, 2);
    append(part_size, 2);
    append(part_size, 2);
  }
  for (size_t i = 0; i + 1 < streams; ++i) {
    append_stream(start + (i * part), part);
  }
  append_stream(start + (part * (streams - 1)), last_part);
  append(0, 1);  // Number_of_Sequences
}

// Two blocks of COUNT literals with the same Huffman table.
static void test_huffman_literals(struct stacktrail_state *state, size_t count,
                                  size_t size_format) {
  static unsigned char expected[BUILT_MAX];
  const size_t size = 2 * count;

  assert(size <= BUILT_MAX);
  for (size_t i = 0; i < size; ++i) {
    expected[i] = literal(i);
  }
  start_frame(size);
  append_huffman_block(0, count, size_format, 0, 0);
  append_huffman_block(count, count, size_format, 1, 1);
  check_built(state, "Huffman literals in two blocks", count, expected, size);
}

// A block of COUNT equal literals, whose header takes HEADER_SIZE bytes.
static void test_rle_literals(struct stacktrail_state *state, size_t count,
                              size_t header_size) {
  static unsigned char expected[BUILT_MAX];

  assert(count <= BUILT_MAX);
  memset(expected, 'x', count);
  start_frame(count);
  append_block_header(header_size + 2, 1);
  // RLE_Literals_Block with the Size_Format 0, 1 or 3
  if (header_size == 1) {
    append((count << 3) | 1, 1);
  } else {
    append((count << 4) | (header_size == 2 ? 5U : 13U), header_size);
  }
  append('x', 1);
  append(0, 1);  // Number_of_Sequences
  check_built(state, "equal literals", count, expected, count);
}

// Blocks with each width of the sizes in them.
static void test_built_blocks(struct stacktrail_state *state) {
  test_sequences(state, 100, 1);
  test_sequences(state, 300, 2);
  test_sequences(state, 0x7f00 + 0x0105, 3);
  test_huffman_literals(state, 200, 0);
  test_huffman_literals(state, 1000, 1);
  test_huffman_literals(state, 5000, 2);
  test_huffman_literals(state, 50000, 3);
  test_rle_literals(state, 20, 1);
  test_rle_literals(state, 2000, 2);
  test_rle_literals(state, 100000, 3);
}

// Test the hand coded samples.

static void test_samples(struct stacktrail_state *state) {
  size_t i;
  size_t offset;

  for (i = 0; i < sizeof tests / sizeof tests[0]; ++i) {
    for (offset = 0; offset < sizeof(uint32_t); ++offset) {
      test_sample(state, &tests[i], offset);
    }
  }
}

// Test a larger text, if available.

static void test_large(struct stacktrail_state *state ATTRIBUTE_UNUSED) {
#ifdef HAVE_ZSTD
  int passed = 0;
  unsigned char *orig_buf;
  size_t orig_bufsize;
  size_t i;
  char *compressed_buf;
  size_t compressed_size;
  size_t chunk_size;
  unsigned char *uncompressed_buf;
  size_t r;

  uncompressed_buf = NULL;
  compressed_buf = NULL;

  orig_buf = read_large_sample(&orig_bufsize);
  if (orig_buf == NULL) {
    printf("UNSUPPORTED: zstd large\n");
    return;
  }

  // Split the input into 100K chunks. This is to approximate the fact that lld
  // splits the input into 1M shards.

  compressed_size = 0;
  compressed_buf = NULL;
  chunk_size = 100 << 10;
  for (i = 0; i < orig_bufsize; i += chunk_size) {
    size_t chunk_input_size;
    size_t chunk_compressed_size;
    char *grown_buf;

    chunk_input_size = orig_bufsize - i;
    if (chunk_input_size > chunk_size) {
      chunk_input_size = chunk_size;
    }

    chunk_compressed_size = ZSTD_compressBound(chunk_input_size);
    grown_buf =
        realloc(compressed_buf, compressed_size + chunk_compressed_size);
    if (grown_buf == NULL) {
      perror("realloc");
      goto fail;
    }
    compressed_buf = grown_buf;

    r = ZSTD_compress(compressed_buf + compressed_size, chunk_compressed_size,
                      orig_buf + i, chunk_input_size, 3);
    if (ZSTD_isError(r)) {
      fprintf(stderr, "zstd compress failed: %s\n", ZSTD_getErrorName(r));
      goto fail;
    }
    compressed_size += r;
  }

  // The sample is never empty.
  // NOLINTNEXTLINE(clang-analyzer-optin.portability.UnixAPI)
  uncompressed_buf = malloc(orig_bufsize);
  if (uncompressed_buf == NULL) {
    perror("malloc");
    goto fail;
  }

  if (!stacktrail_uncompress_zstd(state, (unsigned char *)compressed_buf,
                                  compressed_size, error_callback_create, NULL,
                                  uncompressed_buf, orig_bufsize)) {
    fprintf(stderr, "zstd large: stacktrail_uncompress_zstd failed\n");
    goto fail;
  }

  if (memcmp(uncompressed_buf, orig_buf, orig_bufsize) != 0) {
    size_t j;

    fprintf(stderr, "zstd large: uncompressed data mismatch\n");
    for (j = 0; j < orig_bufsize; ++j) {
      if (orig_buf[j] != uncompressed_buf[j]) {
        fprintf(stderr, "  %zu: got %#x want %#x\n", j, uncompressed_buf[j],
                orig_buf[j]);
      }
    }
    goto fail;
  }

  passed = 1;

fail:
  check_that("zstd large", passed);
  free(orig_buf);
  free(compressed_buf);
  free(uncompressed_buf);

#else  // !HAVE_ZSTD

  printf("UNSUPPORTED: zstd large\n");

#endif  // !HAVE_ZSTD
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: the zstd decompressor of elf_decompress.c on small samples,
  //   which have every kind of block, of literals and of tables, on blocks that
  //   the test builds with every size of a literals header and of the number of
  //   sequences, and on a book that libzstd compresses, where libzstd is
  //   installed.
  // Success criteria: the decompressed bytes are the original ones; a sample
  //   that is cut off or changed at any byte ends without a crash, and one
  //   that is cut off is reported.
  // Why it matters: debug sections may be compressed with zstd; the
  //   library must not depend on libzstd to read them.
  struct stacktrail_state *state;

  state = stacktrail_create_state(argv[0], STACKTRAIL_SUPPORTS_THREADS,
                                  error_callback_create, NULL);

  test_samples(state);
  test_built_blocks(state);
  test_damaged_samples(state, tests, sizeof tests / sizeof tests[0],
                       test_damaged);
  test_large(state);

  exit(failures != 0 ? EXIT_FAILURE : EXIT_SUCCESS);
}
