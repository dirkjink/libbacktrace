// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <signal.h>

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/private/platform_config.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>
#include <libstacktrail/testing/testlib.h>

#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX = 32 };

// What the handler finds, and where it goes on.
static struct info frames[MAX];
static struct bdata full;
static uintptr_t addresses[MAX];
static struct sdata simple;
static sigjmp_buf back;

// The line of the trap; the store is the instruction before it.
static volatile int trap_line;

static int interrupted(void)
    __attribute__((noinline)) ATTRIBUTE_NOCLONE ATTRIBUTE_NOIPA;

static int interrupted(void) {
  trap_line = __LINE__ + 1;
  __builtin_trap();
}

static void on_trap(int signal_number ATTRIBUTE_UNUSED) {
  (void)stacktrail_full(state, 0, callback_one, error_callback_one, &full);
  (void)stacktrail_simple(state, 0, callback_two, error_callback_two, &simple);
  siglongjmp(back, 1);
}

// The index of the frame of interrupted(), or COUNT.
static size_t find_interrupted(const struct info *all, size_t count) {
  size_t i = 0;

  while (i < count && (all[i].function == NULL ||
                       strcmp(all[i].function, "interrupted") != 0)) {
    ++i;
  }
  return i;
}

static void check_interrupted(const char *test, const struct info *all,
                              size_t count) {
  const size_t i = find_interrupted(all, count);
  int failed = 0;

  if (i + 1 >= count) {
    for (size_t frame = 0; frame < count; ++frame) {
      fprintf(stderr, "%s:%d: %s\n",
              all[frame].filename == NULL ? "?" : all[frame].filename,
              all[frame].lineno,
              all[frame].function == NULL ? "?" : all[frame].function);
    }
#if defined(HAVE_MACH_O_DYLD_H) || LIBSTACKTRAIL_IS(OS_OPENBSD)
    // The unwinder belongs to the system.
    if (i == count) {
      printf("UNSUPPORTED: %s: the unwinder ends at the handler\n", test);
      return;
    }
#endif
    fprintf(stderr, "%s: no frame of interrupted() and its caller\n", test);
    failed = 1;
  } else {
    check(test, (int)i, all, trap_line, "interrupted", "signal.test.c",
          &failed);
    if (all[i + 1].function == NULL ||
        strcmp(all[i + 1].function, "main") != 0) {
      fprintf(stderr, "%s: the caller is missing\n", test);
      failed = 1;
    }
  }
  check_that(test, !failed);
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: stacktrail_full() and stacktrail_simple() in a signal
  //   handler. The signal comes from a trap that is the first instruction of
  //   its line.
  // Success criteria: the interrupted function is in the backtrace with the
  //   line of the trap, and its caller behind it.
  // Why it matters: a crash is the main use of the library. The address of an
  //   interrupted frame is the one of the instruction itself; for all others
  //   it is behind the call, and the library goes one back. Here, that would
  //   give the line before the crash.
  static const int signals[] = {SIGILL, SIGTRAP, SIGABRT};
  static struct info lines[MAX];
  struct sigaction action;
  struct bdata looked_up = {.all = lines, .max = MAX};

  state = stacktrail_create_state(argv[0], STACKTRAIL_SUPPORTS_THREADS,
                                  error_callback_create, NULL);
  full.all = frames;
  full.max = MAX;
  simple.addrs = addresses;
  simple.max = MAX;
  // Load the debug information now, not in the handler.
  (void)stacktrail_full(state, 0, callback_one, error_callback_one, &full);
  full.index = 0;

  memset(&action, 0, sizeof action);
  action.sa_handler = on_trap;
  (void)sigemptyset(&action.sa_mask);
  for (size_t i = 0; i < sizeof signals / sizeof signals[0]; ++i) {
    if (sigaction(signals[i], &action, NULL) != 0) {
      perror("sigaction");
      return EXIT_FAILURE;
    }
  }
  if (sigsetjmp(back, 1) == 0) {
    (void)interrupted();
  }

  check_interrupted("stacktrail_full in a signal handler", frames, full.index);
  for (size_t i = 0; i < simple.index; ++i) {
    (void)stacktrail_pcinfo(state, addresses[i], callback_one,
                            error_callback_one, &looked_up);
  }
  check_interrupted("stacktrail_simple in a signal handler", lines,
                    looked_up.index);
  if (full.failed || simple.failed || looked_up.failed) {
    ++failures;
  }
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
