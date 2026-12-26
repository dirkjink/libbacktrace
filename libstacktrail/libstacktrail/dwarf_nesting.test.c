// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/private/platform_config.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/testing/dwarf_unit.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
  START = 0x1000,
  SIZE = 0x100,
  // What a thread of musl gets.
  STACK_SIZE = 128 * 1024,
  // The library allows this many functions inside of each other.
  MAX_FUNCTIONS = 1024,
  // And this many references from a function to its name.
  MAX_REFERENCES = 64,
  BLOCKS = 100000,
};

// The entries that the abbreviations describe.
enum { END, UNIT, FUNCTION, INLINED, BLOCK, NAME, REFERENCE, CODE };

static const unsigned char abbreviations[] = {
    // Compile unit: name, line table, address and size.
    UNIT, 0x11, 1, 0x03, FORM_STRING, 0x10, FORM_SEC_OFFSET, 0x11, FORM_ADDR,
    0x12, FORM_DATA4, 0, 0,
    // Function: name, address and size.
    FUNCTION, 0x2e, 1, 0x03, FORM_STRING, 0x11, FORM_ADDR, 0x12, FORM_DATA4, 0,
    0,
    // Inlined function: the same, and the file and line of the call.
    INLINED, 0x1d, 1, 0x03, FORM_STRING, 0x11, FORM_ADDR, 0x12, FORM_DATA4,
    0x58, FORM_DATA1, 0x59, FORM_DATA2, 0, 0,
    // Block without attributes.
    BLOCK, 0x0b, 1, 0, 0,
    // Function without code: with a name, or with a reference to another one.
    NAME, 0x2e, 0, 0x03, FORM_STRING, 0, 0, REFERENCE, 0x2e, 0, 0x31, FORM_REF4,
    0, 0,
    // Function with code and a reference.
    CODE, 0x2e, 0, 0x31, FORM_REF4, 0x11, FORM_ADDR, 0x12, FORM_DATA4, 0, 0, 0};

// .debug_info with one unit.
static unsigned char info[4 * BLOCKS];
static size_t info_size;

static void put(uint64_t value, size_t width) {
  struct object_file number = {.size = 0};

  object_file_put(&number, value, width);
  memcpy(info + info_size, number.data, width);
  info_size += width;
}

static void begin_entry(int entry, const char *name) {
  put((uint64_t)entry, 1);
  memcpy(info + info_size, name, strlen(name) + 1);
  info_size += strlen(name) + 1;
}

static void put_range(void) {
  put(START, sizeof(void *));
  put(SIZE, 4);
}

static void begin_unit(void) {
  info_size = 4;
  put(4, 2);  // version
  put(0, 4);  // abbreviations
  put(sizeof(void *), 1);
  begin_entry(UNIT, "unit.c");
  put(0, 4);  // line table
  put_range();
}

static void end_unit(void) {
  const size_t size = info_size;

  info_size = 0;
  put(size - 4, 4);
  info_size = size;
}

static void begin_function(void) {
  begin_entry(FUNCTION, "outer");
  put_range();
}

// A function inlined at LINE.
static void begin_inlined(unsigned line) {
  begin_entry(INLINED, "inlined");
  put_range();
  put(1, 1);
  put(line, 2);
}

static void end_entries(size_t count) {
  for (size_t i = 0; i < count; ++i) {
    put(END, 1);
  }
}

// What the lookup of an address reports.
struct frames {
  int count;
  int errors;
  int has_right_lines;
  char last_function[16];
  char message[128];
};

static void on_error(void *data, const char *message,
                     int errnum ATTRIBUTE_UNUSED) {
  struct frames *frames = data;

  ++frames->errors;
  (void)snprintf(frames->message, sizeof frames->message, "%s", message);
}

// The innermost frame has the line 10 of the line table. The next ones have
// the line of a call, which is the number of functions around it.
static int on_frame(void *data, uintptr_t pc ATTRIBUTE_UNUSED,
                    const char *filename ATTRIBUTE_UNUSED, int line,
                    const char *function) {
  struct frames *frames = data;
  static int last_line;

  frames->has_right_lines &=
      frames->count == 0
          ? line == 10
          : frames->count == 1 || (line == last_line - 1 && line > 0);
  last_line = line;
  ++frames->count;
  (void)snprintf(frames->last_function, sizeof frames->last_function, "%s",
                 function == NULL ? "" : function);
  return 0;
}

static void *look_up(void *data) {
  static struct dwarf_unit_sections lines;
  const struct unit_options options = plain_unit(4, START);
  struct frames *frames = data;
  struct stacktrail_base_address base_address;
  struct dwarf_sections sections;
  struct stacktrail_state *dwarf_state;
  fileline fileline_fn = NULL;

  memset(&lines, 0, sizeof lines);
  (void)add_unit(&lines, &options);
  memset(&base_address, 0, sizeof base_address);
  memset(&sections, 0, sizeof sections);
  sections.data[DEBUG_INFO] = info;
  sections.size[DEBUG_INFO] = info_size;
  sections.data[DEBUG_ABBREV] = abbreviations;
  sections.size[DEBUG_ABBREV] = sizeof abbreviations;
  sections.data[DEBUG_LINE] = lines.data[DEBUG_LINE].data;
  sections.size[DEBUG_LINE] = lines.data[DEBUG_LINE].size;

  memset(frames, 0, sizeof *frames);
  frames->has_right_lines = 1;
  dwarf_state = stacktrail_create_state(NULL, 0, on_error, frames);
  if (dwarf_state != NULL &&
      stacktrail_dwarf_add(dwarf_state, base_address, &sections,
                           LIBSTACKTRAIL_IS(ORDER_BIG), NULL, on_error, frames,
                           &fileline_fn, NULL)) {
    dwarf_state->fileline_fn = fileline_fn;
    (void)stacktrail_pcinfo(dwarf_state, START + 4, on_frame, on_error, frames);
  }
  return NULL;
}

// Look the address up in a thread with a small stack.
static struct frames look_up_in_thread(void) {
  static struct frames frames;
  pthread_attr_t attributes;
  pthread_t thread;

  if (pthread_attr_init(&attributes) != 0 ||
      pthread_attr_setstacksize(&attributes, STACK_SIZE) != 0 ||
      pthread_create(&thread, &attributes, look_up, &frames) != 0 ||
      pthread_join(thread, NULL) != 0) {
    perror("thread");
    exit(EXIT_FAILURE);
  }
  (void)pthread_attr_destroy(&attributes);
  return frames;
}

static void test_blocks(void) {
  struct frames frames;

  begin_unit();
  begin_function();
  for (int i = 0; i < BLOCKS; ++i) {
    put(BLOCK, 1);
  }
  begin_inlined(1);
  end_entries(BLOCKS + 3);
  end_unit();
  frames = look_up_in_thread();
  check_that("inlined function inside of many blocks",
             frames.errors == 0 && frames.count == 2 &&
                 frames.has_right_lines &&
                 strcmp(frames.last_function, "outer") == 0);
}

static struct frames look_up_functions(int count) {
  begin_unit();
  begin_function();
  for (int i = 1; i < count; ++i) {
    begin_inlined((unsigned)i);
  }
  end_entries((size_t)count + 1);
  end_unit();
  return look_up_in_thread();
}

static void test_functions(void) {
  // Around the number that one call of the library handles, and the limit.
  static const int counts[] = {1, 2, 32, 33, 34, 64, 65, 66, MAX_FUNCTIONS};
  char test[64];

  for (size_t i = 0; i < sizeof counts / sizeof counts[0]; ++i) {
    const struct frames frames = look_up_functions(counts[i]);

    (void)snprintf(test, sizeof test, "%d functions inside of each other",
                   counts[i]);
    check_that(test, frames.errors == 0 && frames.count == counts[i] &&
                         frames.has_right_lines &&
                         strcmp(frames.last_function, "outer") == 0);
  }
}

static void test_too_many_functions(void) {
  const struct frames frames = look_up_functions(MAX_FUNCTIONS + 1);

  check_that("too many functions inside of each other",
             frames.errors == 1 &&
                 strstr(frames.message, "nested too deeply") != NULL &&
                 frames.count == 1 && frames.has_right_lines &&
                 frames.last_function[0] == '\0');
}

// A function that reaches its name with COUNT references, or never.
static struct frames look_up_references(int count, int has_end) {
  size_t target;

  begin_unit();
  target = info_size;
  if (has_end) {
    begin_entry(NAME, "outer");
  }
  for (int i = has_end ? 1 : 0; i < count; ++i) {
    const size_t entry = info_size;

    // Without an end, the first one refers to itself.
    put(REFERENCE, 1);
    put(target, 4);
    target = entry;
  }
  put(CODE, 1);
  put(target, 4);
  put_range();
  end_entries(1);
  end_unit();
  return look_up_in_thread();
}

static void check_references(const char *test, int count, int has_end,
                             int is_allowed) {
  const struct frames frames = look_up_references(count, has_end);

  check_that(test,
             frames.count == 1 && frames.has_right_lines &&
                 strcmp(frames.last_function, is_allowed ? "outer" : "") == 0 &&
                 (is_allowed ? frames.errors == 0
                             : frames.errors > 0 &&
                                   strstr(frames.message, "too many") != NULL));
}

static void test_references(void) {
  check_references("one reference", 1, 1, 1);
  check_references("as many references as allowed", MAX_REFERENCES, 1, 1);
  check_references("too many references", MAX_REFERENCES + 1, 1, 0);
  check_references("reference to itself", 1, 0, 0);
}

int main(void) {
  // What is tested: debug information with 100000 blocks inside of each other,
  //   with up to 1025 functions that are inlined into each other, and with up
  //   to 65 references, or endless ones, from a function to its name, read by
  //   a thread with a stack of 128 KiB.
  // Success criteria: the lookup gives every inlined function, from the
  //   innermost to the outermost, with the line of its call; beyond the
  //   limits, 1024 functions and 64 references, there is an error and the line
  //   without a name.
  // Why it matters: threads and signal handlers can have small stacks, and a
  //   handler that runs out of stack gives no backtrace at all.
  test_blocks();
  test_functions();
  test_too_many_functions();
  test_references();
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
