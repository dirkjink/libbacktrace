// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail/private/config.h>
#include <libstacktrail/private/internal.h>
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/testing/failing_mmap.h>
#include <libstacktrail/testing/object_file.h>
#include <libstacktrail/testing/testlib.h>

#include <dlfcn.h>
#include <link.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { FUNCTION_LINE = 10, ROUNDS = 50 };

struct plugin {
  const char *path;
  const char *function;
  void *handle;
  uintptr_t address;
};

static struct plugin first = {LIBSTACKTRAIL_TEST_FIRST, "first_function", NULL,
                              0};
static struct plugin other = {LIBSTACKTRAIL_TEST_OTHER, "other_function", NULL,
                              0};

static void load(struct plugin *plugin) {
  plugin->handle = dlopen(plugin->path, RTLD_NOW);
  if (plugin->handle == NULL) {
    fprintf(stderr, "%s\n", dlerror());
    exit(EXIT_FAILURE);
  }
  plugin->address = (uintptr_t)dlsym(plugin->handle, plugin->function);
}

static void unload(const struct plugin *plugin) {
  check_that("dlclose", dlclose(plugin->handle) == 0);
}

static struct lookup lines_of(struct stacktrail_state *test_state,
                              uintptr_t address) {
  struct lookup result;

  memset(&result, 0, sizeof result);
  (void)stacktrail_pcinfo(test_state, address, lookup_on_frame, lookup_on_error,
                          &result);
  return result;
}

static struct lookup symbol_of(struct stacktrail_state *test_state,
                               uintptr_t address) {
  struct lookup result;

  memset(&result, 0, sizeof result);
  (void)stacktrail_syminfo(test_state, address, lookup_on_symbol,
                           lookup_on_error, &result);
  return result;
}

static void on_module(void *data, uintptr_t addr ATTRIBUTE_UNUSED,
                      const char *filename,
                      uintptr_t file_address ATTRIBUTE_UNUSED) {
  *(const char **)data = filename;
}

static const char *module_of(struct stacktrail_state *test_state,
                             uintptr_t address) {
  const char *filename = NULL;

  (void)stacktrail_module(test_state, address, on_module, error_callback_create,
                          &filename);
  return filename;
}

static int has_line(const struct lookup *result, const struct plugin *plugin) {
  return result->calls == 1 && result->errors == 0 &&
         result->frames[0].line == FUNCTION_LINE &&
         strcmp(result->frames[0].function, plugin->function) == 0 &&
         strstr(result->frames[0].file, "named_module.c") != NULL;
}

static int is_module(const char *filename, const struct plugin *plugin) {
  return filename != NULL && strcmp(filename, plugin->path) == 0;
}

// A state that has read the program and its libraries already.
static struct stacktrail_state *used_state(const char *program, int flags) {
  struct stacktrail_state *const test_state =
      stacktrail_create_state(program, flags, error_callback_create, NULL);
  struct lookup result;

  if (test_state == NULL) {
    exit(EXIT_FAILURE);
  }
  result = lines_of(test_state, (uintptr_t)used_state);
  check_that("the program",
             result.calls == 1 &&
                 strcmp(result.frames[0].function, "used_state") == 0);
  return test_state;
}

// Each function is the first one that sees the plugin.
static void test_loaded_later(const char *program, int flags) {
  struct stacktrail_state *states[3];
  struct lookup result;
  int count;

  for (size_t i = 0; i < sizeof states / sizeof states[0]; ++i) {
    states[i] = used_state(program, flags);
  }
  load(&first);
  result = lines_of(states[0], first.address);
  check_that("the line in a plugin", has_line(&result, &first));
  result = symbol_of(states[1], first.address);
  check_symbol("the symbol in a plugin", &result, first.function,
               first.address);
  check_that("the module of a plugin",
             is_module(module_of(states[2], first.address), &first));

  count = get_nr_mmaps();
  result = lines_of(states[0], first.address);
  check_that("the plugin again", has_line(&result, &first));
  check_that("it is not read again", get_nr_mmaps() == count);
  unload(&first);
  result = lines_of(states[0], first.address);
  check_that("names stay after dlclose", has_line(&result, &first));
}

// Also a plugin that the state has read at the start is replaced.
static void test_replaced(const char *program, int flags, int is_loaded) {
  struct stacktrail_state *test_state;
  struct lookup result;
  uintptr_t address;
  int count = 0;

  if (is_loaded) {
    load(&first);
  }
  test_state = used_state(program, flags);
  if (!is_loaded) {
    load(&first);
  }
  address = first.address;
  result = lines_of(test_state, address);
  check_that("the first plugin", has_line(&result, &first));
  for (int i = 0; i < ROUNDS; ++i) {
    struct plugin *const gone = i % 2 == 0 ? &first : &other;
    struct plugin *const present = i % 2 == 0 ? &other : &first;

    unload(gone);
    load(present);
    if (present->address != address) {
      printf("the system chose another address\n");
      address = present->address;
    }
    result = lines_of(test_state, address);
    check_that("the line in its successor", has_line(&result, present));
    result = symbol_of(test_state, address);
    check_symbol("the symbol in its successor", &result, present->function,
                 address);
    check_that("the module of its successor",
               is_module(module_of(test_state, address), present));
    if (i == 1) {
      count = get_nr_mmaps();
    }
  }
  check_that("known plugins are not read again", get_nr_mmaps() == count);
  unload(ROUNDS % 2 == 0 ? &first : &other);
}

// What the threads of test_threads share.  Each round, all look up at once.
enum { THREADS = 4 };
static struct {
  struct stacktrail_state *state;
  const struct plugin *plugin;
  pthread_barrier_t start;
  pthread_barrier_t end;
  int wrong;
} shared;

static void *look_up_each_round(void *data) {
  for (int i = 0; i < ROUNDS; ++i) {
    (void)pthread_barrier_wait(&shared.start);
    const struct lookup result = lines_of(shared.state, shared.plugin->address);
    if (!has_line(&result, shared.plugin)) {
      (void)stacktrail_sync_fetch_and_add(&shared.wrong, 1);
    }
    (void)pthread_barrier_wait(&shared.end);
  }
  return data;
}

// Several threads read a plugin at once, and later find it replaced.
static void test_threads(const char *program) {
  pthread_t threads[THREADS];

  shared.state = used_state(program, STACKTRAIL_FLAG_THREADED);
  (void)pthread_barrier_init(&shared.start, NULL, THREADS + 1);
  (void)pthread_barrier_init(&shared.end, NULL, THREADS + 1);
  for (int i = 0; i < THREADS; ++i) {
    if (pthread_create(&threads[i], NULL, look_up_each_round, NULL) != 0) {
      perror("pthread_create");
      exit(EXIT_FAILURE);
    }
  }
  for (int i = 0; i < ROUNDS; ++i) {
    struct plugin *const plugin = i % 2 == 0 ? &first : &other;

    load(plugin);
    shared.plugin = plugin;
    (void)pthread_barrier_wait(&shared.start);
    (void)pthread_barrier_wait(&shared.end);
    unload(plugin);
  }
  for (int i = 0; i < THREADS; ++i) {
    (void)pthread_join(threads[i], NULL);
  }
  check_that("no thread finds the names of another plugin", shared.wrong == 0);
}

// Let all requests for memory fail, also those that TEST_STATE could satisfy
// with what it has kept.
static void use_up_memory(struct stacktrail_state *test_state) {
  set_mmap_fails(1);
  for (size_t size = (size_t)1 << 24; size >= 8; size /= 2) {
    while (stacktrail_alloc(test_state, size, NULL, NULL) != NULL) {
    }
  }
}

static void test_no_memory(const char *program, int flags) {
  struct stacktrail_state *const test_state = used_state(program, flags);
  struct lookup result;

  load(&first);
  use_up_memory(test_state);
  result = lines_of(test_state, first.address);
  check_that("a lookup without memory", result.calls + result.errors == 1);
  set_mmap_fails(0);
  result = lines_of(test_state, first.address);
  check_that("the next one with memory", has_line(&result, &first));
  unload(&first);
}

// Whether RESULT names the function of PLUGIN.
static int is_named(const struct lookup *result, const struct plugin *plugin) {
  return result->calls > 0 &&
         strcmp(result->frames[0].function, plugin->function) == 0;
}

// Load the second plugin after the first one, which was at ADDRESS and which
// TEST_STATE has read only in part.  HAS_LINES says that it finds lines in what
// is loaded later.
static void check_successor(struct stacktrail_state *test_state,
                            uintptr_t address, int has_lines) {
  struct lookup result;

  load(&other);
  if (other.address != address) {
    printf("the system chose another address\n");
    unload(&other);
    return;
  }
  use_up_memory(test_state);
  result = lines_of(test_state, address);
  check_that("no name of the first plugin without memory",
             !is_named(&result, &first));
  set_mmap_fails(0);
  result = lines_of(test_state, address);
  check_that("no name of the first plugin", !is_named(&result, &first));
  if (has_lines) {
    check_that("the line in the second plugin", has_line(&result, &other));
  }
  result = symbol_of(test_state, address);
  check_that("no symbol of the first plugin",
             strcmp(result.name, first.function) != 0);
  unload(&other);
}

// A lookup reads a plugin with more memory each time, until there is enough.
static void test_partly_read(const char *program, int flags) {
  enum { STEP = 128, BLOCK = 1 << 16 };
  int has_line_now = 0;

  for (size_t size = 0; !has_line_now && size < BLOCK; size += STEP) {
    struct stacktrail_state *const test_state = used_state(program, flags);
    void *const block =
        stacktrail_alloc(test_state, BLOCK, error_callback_create, NULL);
    struct lookup result;
    uintptr_t address;
    int is_unit_lost;

    if (block == NULL) {
      exit(EXIT_FAILURE);
    }
    load(&first);
    address = first.address;
    use_up_memory(test_state);
    // The state keeps it for the next requests.
    stacktrail_free(test_state, block, size, error_callback_create, NULL);
    result = lines_of(test_state, address);
    has_line_now = has_line(&result, &first);
    // The lookup itself had too little memory for the lines, and has said so.
    // They are not read again, but the symbols are there.
    is_unit_lost =
        result.errors > 0 && strcmp(result.message, failing_mmap_name()) == 0;
    set_mmap_fails(0);

    // Half of the states never get enough memory for the first plugin.
    if (size / STEP % 2 == 0) {
      result = lines_of(test_state, address);
      check_that("a plugin is read again",
                 has_line(&result, &first) ||
                     (is_unit_lost && is_named(&result, &first)));
      result = symbol_of(test_state, address);
      check_symbol("its symbol", &result, first.function, address);
    }
    unload(&first);
    check_successor(test_state, address, 1);
  }
  check_that("a plugin is read with enough memory", has_line_now);
}

// The memory runs out at the start, while the plugin is read, which is the last
// of the modules.
static void test_partly_read_at_start(const char *program, int flags) {
  // More than the plugin takes.
  enum { REQUESTS_FOR_PLUGIN = 24 };
  int requests;

  load(&first);
  requests = get_nr_mmaps();
  (void)used_state(program, flags);
  requests = get_nr_mmaps() - requests;
  unload(&first);

  for (int i = 0; i <= REQUESTS_FOR_PLUGIN && i <= requests; ++i) {
    struct stacktrail_state *const test_state =
        stacktrail_create_state(program, flags, error_callback_create, NULL);
    uintptr_t address;

    if (test_state == NULL) {
      exit(EXIT_FAILURE);
    }
    load(&first);
    address = first.address;
    set_mmap_fails_after(requests - i);
    (void)lines_of(test_state, address);
    set_mmap_fails(0);
    unload(&first);
    check_successor(test_state, address, 0);
  }
}

static void *look_up_in_thread(void *data) {
  struct lookup *const result = malloc(sizeof *result);

  if (result != NULL) {
    *result = lines_of(data, first.address);
  }
  return result;
}

// The dynamic linker holds its lock during this call.
static int while_locked(struct dl_phdr_info *info ATTRIBUTE_UNUSED,
                        size_t size ATTRIBUTE_UNUSED, void *data) {
  pthread_t thread;
  void *result = NULL;

  if (pthread_create(&thread, NULL, look_up_in_thread, data) != 0 ||
      pthread_join(thread, &result) != 0 || result == NULL) {
    check_that("a thread", 0);
    return 1;
  }
  check_that("a lookup while the dynamic linker is locked",
             has_line(result, &first));
  free(result);
  return 1;
}

int main(int argc ATTRIBUTE_UNUSED, char **argv) {
  // What is tested: plugins that are loaded with dlopen() after the first
  //   lookup of a state, for each combination of its flags: the first lookup in
  //   one, another plugin at the address of an unloaded one, also for several
  //   threads at once, a lookup without memory, one for which the memory runs
  //   out at each point of reading a plugin, and one while the dynamic linker
  //   holds its lock.
  // Success criteria: line, symbol and module are those of the plugin that is
  //   there now; a plugin that is known is not read again; without memory there
  //   is no name, above all none of a plugin that was there before, and the
  //   next lookup tries again; the test ends.
  // Why it matters: programs with plugins load them at any time. The name of
  //   another plugin would be worse than none, and a signal handler that waits
  //   for the dynamic linker can wait for ever.
  for (int flags = 0; flags <= TEST_FLAGS_MAX; ++flags) {
    printf("flags %d\n", flags);
    object_file_set_flags(flags);
    test_loaded_later(argv[0], flags);
    test_replaced(argv[0], flags, 0);
    test_replaced(argv[0], flags, 1);
    test_no_memory(argv[0], flags);
    test_partly_read(argv[0], flags);
    test_partly_read_at_start(argv[0], flags);
  }

  object_file_set_flags(STACKTRAIL_FLAG_THREADED);
  struct stacktrail_state *const locked_state =
      used_state(argv[0], STACKTRAIL_FLAG_THREADED);
  test_threads(argv[0]);
  load(&first);
  (void)dl_iterate_phdr(while_locked, locked_state);
  unload(&first);
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
