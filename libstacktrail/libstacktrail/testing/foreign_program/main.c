// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

// A program for other systems and processors, which foreign_program.test.c
// reads and never runs. It needs no system headers or libraries, so a compiler
// alone can build it for any target (tools/build_foreign_program.sh).
//
// The comments are for the test: BEGIN and END enclose the lines of a function,
// AT names a line that the debug information must lead to. No two functions may
// have the same code: GCC makes one of them.

#include <libstacktrail/testing/foreign_program/inlined.h>

#define NOINLINE __attribute__((noinline))

extern int generated(int x);
extern int second_file(int x);
extern void start(void);

volatile int shared_value = 1;

// second.c has a function with this name too.
// BEGIN same_name
static NOINLINE int same_name(int x) {
  return x - shared_value;  // AT same_name_main
}
// END same_name

// BEGIN plain
NOINLINE int plain(int x) {
  shared_value = x;  // AT plain
  return x + 1;
}
// END plain

// BEGIN nested
NOINLINE int nested(int x) {
  shared_value = 5;
  return middle(x) + 2;  // AT nested_calls_middle
}
// END nested

// The same inline function twice.
// BEGIN twice
NOINLINE int twice(int x) {
  x = inner(x);  // AT twice_first
  shared_value = 6;
  return inner(x);  // AT twice_second
}
// END twice

// BEGIN loop
NOINLINE int loop(int count) {
  int x = 0;
  for (int i = 0; i < count; ++i) {
    x = inner(x) ^ i;  // AT loop_calls_inner
  }
  return x;
}
// END loop

// BEGIN rare
static NOINLINE __attribute__((cold)) void rare(int x) {
  shared_value = x;  // AT rare
}
// END rare

// Compilers can move the unlikely part to another place.
// BEGIN split
NOINLINE int split(int x) {
  if (__builtin_expect(shared_value == 77, 0)) {
    rare(x);
    shared_value = 78;  // AT split_unlikely
    rare(x + 1);
  }
  return x * 3 + shared_value;  // AT split_likely
}
// END split

// More characters than the name field of a COFF symbol has.
// BEGIN name_with_more_than_eight_characters
NOINLINE int name_with_more_than_eight_characters(int x) {
  return x ^ shared_value;  // AT long_name
}
// END name_with_more_than_eight_characters

// Linkers remove it if they are told to; its debug information stays.
// BEGIN never_called
NOINLINE int never_called(int x) { return x + 2 * shared_value; }
// END never_called

// BEGIN start
void start(void) {
  int x = plain(1);
  x = nested(x);
  x = twice(x);
  x = loop(x);
  x = split(x);
  x = name_with_more_than_eight_characters(x);
  x = generated(x);
  x = same_name(x);
  x = second_file(x);
  shared_value = x;  // AT start
}
// END start

// The code of a generator such as Bison, with the lines of its input. At the
// end, because the lines of this file do not continue behind it.
#line 500 "generated.y"
NOINLINE int generated(int x) {  // 500
  shared_value = x;              // 501
  return x + 9;
}
