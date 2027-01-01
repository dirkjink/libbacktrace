# Usage guide

How to add stacktrail to a program, print backtraces and handle crashes.
The [API reference](https://dirkjink.github.io/stacktrail/api/libstacktrail/)
describes every function and parameter; this page shows how they work
together.

The examples were run on x86-64 GNU/Linux with GCC. The signal handling
example needs a POSIX system.

## Add the library to a program

Build and install it first, as the
[README](https://github.com/dirkjink/stacktrail#quick-start) shows, or
[install it with vcpkg](#install-it-with-vcpkg). In a CMake project, link the
imported target:

```cmake
cmake_minimum_required(VERSION 3.28)
project(app LANGUAGES C)

find_package(libstacktrail 1.0 CONFIG REQUIRED)

add_executable(app main.c)
target_link_libraries(app PRIVATE stacktrail::stacktrail)
```

```sh
cmake -S . -B build -DCMAKE_PREFIX_PATH=<prefix> -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
```

The program can use C99 or any newer standard, or C++. Link the library
statically, which is the default. A shared library is possible
(`-DBUILD_SHARED_LIBS=ON`), but its ABI may change with every version: rebuild the
program after an update.

Without CMake:

```sh
cc -g main.c -I<prefix>/include -L<prefix>/lib -lstacktrail -lunwindtrail -o app
```

Leave out `-lunwindtrail` if the library was built without
[unwindtrail](decisions/0005-unwindtrail.md).

Compile the program with `-g`. File names and line numbers come from the
DWARF debug information, and optimized code can have it too (`-O2 -g`).

### Install it with vcpkg

The ports are not in the registry of vcpkg itself, but in the
[vcpkg registry of dirkjink](https://github.com/dirkjink/vcpkg-registry), the central
one for the libraries of this GitHub account. Name it in `vcpkg-configuration.json`,
beside the `vcpkg.json` of your project:

```json
{
  "default-registry": {
    "kind": "git",
    "repository": "https://github.com/microsoft/vcpkg",
    "baseline": "<commit of vcpkg>"
  },
  "registries": [
    {
      "kind": "git",
      "repository": "https://github.com/dirkjink/vcpkg-registry",
      "baseline": "<commit of the registry>",
      "packages": ["libstacktrail", "libstacktrail-cpp"]
    }
  ]
}
```

The baselines are full commit hashes. This prints the newest one of the registry:

```sh
git ls-remote https://github.com/dirkjink/vcpkg-registry.git refs/heads/main
```

Then add the port to `vcpkg.json`:

```json
{
  "dependencies": ["libstacktrail"]
}
```

Configure the project with the toolchain file of vcpkg. `find_package()` and the
target stay the same as above:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake
```

For [C++](#c-programs), use the port `libstacktrail-cpp`, which installs the C library
too. On Windows, choose a triplet for MinGW such as `x64-mingw-dynamic`, for the
target and the host, because vcpkg uses MSVC by default. The
[README of the registry](https://github.com/dirkjink/vcpkg-registry#use-the-ports)
has the command.

## Print a backtrace

```c
#include <libstacktrail/stacktrail.h>

#include <stdio.h>

static struct stacktrail_state *state;

static void on_error(void *data, const char *msg, int errnum) {
  (void)data;
  fprintf(stderr, "libstacktrail: %s (%d)\n", msg, errnum);
}

static void work(void) { stacktrail_print(state, 0, stderr); }

int main(void) {
  state = stacktrail_create_state(NULL, STACKTRAIL_FLAG_THREADED, on_error,
                                 NULL);
  if (state == NULL) {
    return 1;
  }
  work();
  return 0;
}
```

The output starts like this:

```text
    #0 0x5ca2819c13ee in work /home/user/app/main.c:12
    #1 0x5ca2819c13ee in main /home/user/app/main.c:19
```

Both frames have the same address because the compiler inlined `work()` into
`main()`. The debug information still describes both.

The format is that of the sanitizers of GCC and Clang. A frame without a line
has its symbol and the offset in it, and one without a symbol `???`. Both end with
the program or shared library and the address in its file:

```text
    #7 0x55b762a613f4 in _start+0x24 (/home/user/app/app+0x13f4)
```

`addr2line -e /home/user/app/app 0x13f4` looks that address up later, also in a copy
of the file with debug information. For another format, see
[Format the frames yourself](#format-the-frames-yourself).

The rules for the state:

- **Create it once** and keep it for the life of the program. It cannot be
  freed, so a new state for every backtrace leaks memory. Only the state of
  [another file](#look-into-another-file) can be freed.
- **Pass `NULL` as the file name.** The library then finds the running
  executable itself. A name of your own must stay valid as long as the state; to
  read a file that does not run, see [Look into another file](#look-into-another-file).
- **Pass `STACKTRAIL_FLAG_THREADED` (1) as the flags** if more than one thread
  may use the state. This requires `STACKTRAIL_SUPPORTS_THREADS` to be 1.
- **Pass an error callback** if you want to know why something failed. With
  `NULL`, the library ignores errors.

Creating the state reads no files. The first call that needs symbols or line
numbers does that, so it is slower than the later ones.

## Choose the flags

The second argument of `stacktrail_create_state()` is 0 or a combination of these
flags with `|`:

| Flag | Value | Effect | Allowed if this is 1 |
| --- | --- | --- | --- |
| `STACKTRAIL_FLAG_THREADED` | 1 | several threads may use the state at the same time | `STACKTRAIL_SUPPORTS_THREADS` |
| `STACKTRAIL_FLAG_MOREDATA` | 2 | the callbacks [get more data per frame](#get-more-data-per-frame) | `STACKTRAIL_SUPPORTS_MOREDATA` |
| `STACKTRAIL_FLAG_FILE_ONLY` | 4 | the state describes [another file](#look-into-another-file), not the running program | `STACKTRAIL_SUPPORTS_FILE_ONLY` |

With a flag that is not allowed, `stacktrail_create_state()` calls the error
callback and returns `NULL`. The macros in the last column are described in
[Check for support at compile time](#check-for-support-at-compile-time).

## Choose a function

| Function | Gives you | Needs |
| --- | --- | --- |
| `stacktrail_print()` | the current stack, printed to a `FILE *` | debug information |
| `stacktrail_print_demangled()` | the same, with names that [your demangler](#c-programs) makes readable | debug information |
| `stacktrail_full()` | the current stack; a callback per frame with file, line and function | debug information |
| `stacktrail_simple()` | the current stack; a callback per frame with the address only | nothing |
| `stacktrail_pcinfo()` | file, line and function of one code address | debug information |
| `stacktrail_syminfo()` | symbol name, start and size for one address | symbol table |
| `stacktrail_module()` | program or shared library of one address, and the address in its file | nothing |

Without enough memory, a lookup reports an error and finds less, for example only the
name of the function. The next one tries again.

Where debug information is missing, the first three and `stacktrail_pcinfo()`
fall back to the symbol table: you get the function name, but no file or line.
The same goes for a function that incomplete debug information leaves out.

## Format the frames yourself

`stacktrail_full()` calls your function for each frame. The `data` pointer
carries your own state. `PRIxPTR` from `<inttypes.h>` prints an address in full;
`%lx` would cut it off on 64-bit Windows:

```c
struct trace {
  FILE *out;
  int depth;
  int max_depth;
};

static int on_frame(void *data, uintptr_t pc, const char *filename, int lineno,
                    const char *function) {
  struct trace *trace = data;

  fprintf(trace->out, "#%d 0x%" PRIxPTR " %s at %s:%d\n",
          trace->depth, pc, function != NULL ? function : "???",
          filename != NULL ? filename : "???", lineno);
  ++trace->depth;
  return trace->depth >= trace->max_depth;  // non-zero stops the trace
}

void print_trace(struct stacktrail_state *state) {
  struct trace trace = {.out = stderr, .max_depth = 32};

  // Skip one frame: print_trace() itself.
  stacktrail_full(state, 1, on_frame, on_error, &trace);
}
```

- `filename` and `function` may be `NULL`, and `lineno` may be 0.
- Both strings may become invalid when the callback returns. Copy them if you
  need them later.
- `skip` counts from the function that calls `stacktrail_full()`. A function
  that was inlined counts as a frame of its own. Do not pass a negative number:
  the first frame is then unspecified.
- The error callback receives the same `data` pointer as the frame callback.
- The last frame can be the end marker of the stack, with the address
  `0xffffffffffffffff` and no name. Drop it by checking for
  `pc == UINTPTR_MAX`.

## Capture now, resolve later

Profilers and allocation trackers take many backtraces and print few of them.
Save the addresses with `stacktrail_simple()`, which reads no debug
information, and look them up when you need them:

```c
#define MAX_FRAMES 64

struct stack {
  uintptr_t pcs[MAX_FRAMES];
  int count;
};

static int save_pc(void *data, uintptr_t pc) {
  struct stack *stack = data;

  stack->pcs[stack->count++] = pc;
  return stack->count == MAX_FRAMES;
}

void capture(struct stacktrail_state *state, struct stack *stack) {
  stack->count = 0;
  stacktrail_simple(state, 1, save_pc, on_error, stack);
}

void print_stack(struct stacktrail_state *state, const struct stack *stack) {
  struct trace trace = {.out = stderr, .max_depth = 1000};

  for (int i = 0; i < stack->count; ++i) {
    stacktrail_pcinfo(state, stack->pcs[i], on_frame, on_error, &trace);
  }
}
```

`stacktrail_pcinfo()` can call `on_frame()` several times for one address: once
for each inlined function, innermost first.

The addresses are valid only in the process that captured them. Resolve them
there, or save them in a form that [another run](#save-addresses-for-another-run)
can read.

## Save addresses for another run

The system loads a program at another address each time. `stacktrail_module()`
turns an address into one that stays the same: the file, and the address in it.

```c
static void on_module(void *data, uintptr_t addr, const char *filename,
                      uintptr_t file_address) {
  if (filename != NULL) {
    fprintf(data, "%s 0x%" PRIxPTR "\n", filename, file_address);
  } else {
    fprintf(data, "? 0x%" PRIxPTR "\n", addr);
  }
}

void save_stack(struct stacktrail_state *state, const struct stack *stack,
                FILE *report) {
  for (int i = 0; i < stack->count; ++i) {
    stacktrail_module(state, stack->pcs[i], on_module, on_error, report);
  }
}
```

Look the addresses up with [a state for the file](#look-into-another-file) or with
`addr2line`. The file must be from the same build; it may be the copy with debug
information of a program that was [shipped without](#ship-without-debug-information).

After the first call that needs symbols or line numbers, `stacktrail_module()` only
reads memory on GNU/Linux and macOS, so a signal handler may call it. `fprintf()` is
not for signal handlers.

## Look up a symbol

`stacktrail_syminfo()` finds the function or variable that contains an address:

```c
static void on_symbol(void *data, uintptr_t pc, const char *symname,
                      uintptr_t symval, uintptr_t symsize) {
  (void)data;
  (void)symsize;
  if (symname == NULL) {
    printf("0x%" PRIxPTR ": no symbol\n", pc);
  } else {
    printf("0x%" PRIxPTR ": %s+0x%" PRIxPTR "\n", pc, symname,
           pc - symval);
  }
}

void print_symbol(struct stacktrail_state *state, const void *address) {
  stacktrail_syminfo(state, (uintptr_t)address, on_symbol, on_error, NULL);
}
```

Variables work only if `STACKTRAIL_SUPPORTS_DATA` is 1, which excludes
Windows. Functions always work.

## Print a backtrace when the program crashes

A signal can interrupt the program anywhere, even while it holds a lock, for
example inside `malloc()` or `dlopen()`. If the handler then calls a function
that needs the same lock, it waits forever: the lock is released only by the code
that the handler has interrupted. The program hangs instead of printing a
backtrace. Functions without this problem are called async-signal-safe, and a
handler may call only those. That has four consequences:

1. **Take one backtrace before installing the handler.** The first one loads
   the debug information and calls `dl_iterate_phdr()`, which is not
   async-signal-safe. Creating the state is not enough.
2. **Do not use `stacktrail_print()` in the handler.** It calls `fprintf()`. Use
   `stacktrail_full()` with a callback that calls `write()`.
3. **Check `STACKTRAIL_USES_MALLOC`.** If it is 1, only `stacktrail_simple()` is
   safe in a handler. It is 0 on systems with an anonymous `mmap()`, such as
   GNU/Linux, and on Windows. There, a state with the flag THREADED also reads
   the DLLs that were loaded since the last lookup, which is not safe in a
   handler: make a lookup after loading one.
4. **Create the state with THREADED**, even if the program has only one thread.
   The signal can interrupt a lookup, and without the flag the handler would
   then use the memory lists of the state while they are being changed.

```c
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>

#include <signal.h>
#include <string.h>
#include <unistd.h>

static struct stacktrail_state *state;

static void put_string(const char *s) {
  ssize_t ignored = write(STDERR_FILENO, s, strlen(s));
  (void)ignored;
}

static void put_number(int n) {
  char buf[12];
  char *p = buf + sizeof buf;

  *--p = '\0';
  do {
    *--p = (char)('0' + n % 10);
    n /= 10;
  } while (n > 0);
  put_string(p);
}

static void on_error(void *data, const char *msg, int errnum) {
  (void)data;
  (void)errnum;
  put_string("libstacktrail: ");
  put_string(msg);
  put_string("\n");
}

static int on_frame(void *data, uintptr_t pc, const char *filename, int lineno,
                    const char *function) {
  int *frames_left = data;

  (void)pc;
  put_string(function != NULL ? function : "???");
  put_string(" at ");
  put_string(filename != NULL ? filename : "???");
  put_string(":");
  put_number(lineno);
  put_string("\n");
  return --*frames_left == 0;
}

static int ignore_frame(void *data, uintptr_t pc, const char *filename,
                        int lineno, const char *function) {
  (void)data;
  (void)pc;
  (void)filename;
  (void)lineno;
  (void)function;
  return 0;
}

static void on_crash(int sig) {
  int frames_left = 64;  // a stack overflow has thousands

  put_string("fatal signal ");
  put_number(sig);
  put_string("\n");
  stacktrail_full(state, 0, on_frame, on_error, &frames_left);
  // SA_RESETHAND restored the default action, so this ends the program.
  raise(sig);
}

int install_crash_handler(void) {
  static const int signals[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT};
  static char stack[256 * 1024];
  stack_t alternate = {.ss_sp = stack, .ss_size = sizeof stack};
  struct sigaction action = {.sa_handler = on_crash,
                             .sa_flags = SA_ONSTACK | SA_RESETHAND};

  state = stacktrail_create_state(NULL, STACKTRAIL_SUPPORTS_THREADS, on_error,
                                 NULL);
  if (state == NULL) {
    return -1;
  }
  // Load the debug information now, not in the handler.
  stacktrail_full(state, 0, ignore_frame, on_error, NULL);

  // With a stack of its own, the handler also works after a stack overflow.
  if (sigaltstack(&alternate, NULL) != 0) {
    return -1;
  }
  sigemptyset(&action.sa_mask);
  for (size_t i = 0; i < sizeof signals / sizeof signals[0]; ++i) {
    if (sigaction(signals[i], &action, NULL) != 0) {
      return -1;
    }
  }
  return 0;
}
```

Call `install_crash_handler()` at the start of `main()`. The first two frames
of the output are the handler and the system's signal code; the function that
crashed comes third.

On macOS and OpenBSD, do not rely on that: in our tests on macOS 15 and OpenBSD 8.0, the
backtrace from a signal handler did not contain the interrupted function.

`sigaltstack()` applies to the calling thread only. Every other thread that
should survive its own stack overflow long enough to print needs its own
alternate stack.

A handler is a best effort: if the crash has damaged the stack or the
library's memory, the backtrace can be incomplete or fail.

The same preparation applies if you call the library from inside `malloc()`:
take one backtrace outside of it first.

### Set memory aside

After the first backtrace, the library needs little more memory: only for the lines
of source files that no backtrace has touched yet. If the system has no memory left
at that moment, frames of such files have only the name from the symbol table.
`stacktrail_reserve()` sets memory aside for them. Call it once after the first
backtrace, in `install_crash_handler()` for example:

```c
#if !STACKTRAIL_USES_MALLOC
stacktrail_reserve(state, 1024 * 1024, on_error, NULL);
#endif
```

- **It is no guarantee.** What does not fit into the rest of the reserve still comes
  from the system. Tables that grow need more than their final size, so be generous.
- **Any later lookup uses it,** not only one after a crash. Call the function again to
  fill it up; it does nothing if the reserve still has that size in one piece, or if the
  library has many free blocks of that size.
- **Do not call it in a signal handler.**
- **It needs `mmap()`, or `VirtualAlloc()` on Windows.** Where
  `STACKTRAIL_USES_MALLOC` is 1, it reports an error.

## C++ programs

A second library, `libstacktrail-cpp`, has the interface of `std::stacktrace` from
C++23, for programs in C++17 and newer. It demangles the names and needs no state:

```cpp
#include <libstacktrail-cpp/stacktrace.hpp>

#include <iostream>

void load(int id) {
  std::cerr << "cannot load " << id << '\n' << stacktrail::stacktrace::current();
}
```

```cmake
find_package(libstacktrail-cpp 0.2 CONFIG REQUIRED)
target_link_libraries(app PRIVATE stacktrail::stacktrail-cpp)
```

The header and its classes are named after the standard header `<stacktrace>`, only the
library and the namespace are called *stacktrail*.

Install `libstacktrail` first, then `libstacktrail-cpp` in the same way. Without CMake, link
`-lstacktrail-cpp -lstacktrail -lunwindtrail`, in this order. Build the library with the same C++
standard library as the program, libstdc++ or libc++, because its functions return
`std::string` and `std::vector`; the compiler may be another one. A program moves over from
`std::stacktrace` by changing the header and the namespace.

| To | Use |
| --- | --- |
| capture a trace, which reads no debug information | `stacktrace::current()`, with a number of frames to skip and a largest depth if needed |
| print it | `<<`, `to_string()` or, from C++20 on, `std::format()` |
| look at one entry | `description()`, `source_file()`, `source_line()` |
| also see the functions that were inlined there, and the distance from the start of the symbol | `frames()` |
| find the module, for [another run](#save-addresses-for-another-run) | `find_module()` |
| learn why a name is missing | `set_error_handler()`, before the first lookup |
| take the memory from a `std::pmr::memory_resource` | `stacktrail::pmr::stacktrace` |

`static` functions compiled by GCC appear without namespace and parameters, because GCC
leaves them out of the debug information. Each lookup reads the debug information
again: to get the name, the file and the line of an entry, call `frames()` once.

The error handler gets a pointer of your choice with each call, for example to a logger:

```cpp
void on_error(void* data, const char* message, int) noexcept {
  static_cast<Logger*>(data)->write(message);
}

stacktrail::set_error_handler(&on_error, &logger);
```

There is one handler for the whole program, and several threads can call it at once. The
logger must live until the program ends, because another thread may still be using it
after the handler was replaced.

Without memory, `current()` returns an empty trace, and a lookup throws
`std::bad_alloc`. The next call tries again. In a program that is compiled with
`-fno-exceptions`, a lack of memory ends the program instead.

On a Mac with Apple silicon, code that is compiled with `-fno-exceptions` also needs
`-funwind-tables`, because Clang leaves out the unwind tables there and a trace ends at the
first function without them. `current()` is compiled as part of your program, so the trace
can even be empty. CMake adds the option to every target that links
`stacktrail::stacktrail-cpp`. Add it yourself if you build without CMake, and for other
libraries in your program that are compiled with `-fno-exceptions`.

Read `stacktrace_frame` and `module_address` through the names of their members, not with
structured bindings: later versions can add members. The namespace `stacktrail::details` is
not part of the interface.

Do not use this library in a signal handler, because it allocates memory. Save the
addresses with `stacktrail_simple()` there, and turn them into entries later with
`stacktrace_entry::from_native_handle()`.

### The C library in C++

The header `<libstacktrail/stacktrail.h>` works in C++ as it is. Function names arrive mangled, for example
`_ZN1n1W3runIiEEvT_`. The library has no demangler, but
`stacktrail_print_demangled()` prints what your callback makes of a name. The C++
runtime can do that:

```cpp
#include <libstacktrail/stacktrail.h>

#include <cxxabi.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

// The buffer of the last name; __cxa_demangle() makes it larger if needed.
struct Demangler {
  char *buffer = nullptr;
  std::size_t size = 0;
  Demangler() = default;
  Demangler(const Demangler &) = delete;
  Demangler &operator=(const Demangler &) = delete;
  ~Demangler() { std::free(buffer); }
};

extern "C" const char *demangle(void *data, const char *name) {
  // Without this check, a C function named "i" would become "int".
  if (std::strncmp(name, "_Z", 2) != 0) {
    return nullptr;
  }
  auto *demangler = static_cast<Demangler *>(data);
  int status = 0;
  char *result = abi::__cxa_demangle(name, demangler->buffer, &demangler->size, &status);
  if (result == nullptr) {
    return nullptr;  // The name is printed as it is.
  }
  demangler->buffer = result;
  return result;
}

void print_stack(stacktrail_state *state) {
  Demangler demangler;
  stacktrail_print_demangled(state, 0, stderr, demangle, &demangler);
}
```

The same function serves in the callbacks of `stacktrail_full()` and the others.

`__cxa_demangle()` allocates memory, so do not call it in a signal handler. Write the
mangled names there, as in
[Print a backtrace when the program crashes](#print-a-backtrace-when-the-program-crashes),
and pipe the output through `c++filt`. Callbacks must not throw exceptions: they
would pass through C code.

## Get more data per frame

With the flag `STACKTRAIL_FLAG_MOREDATA` (2), the `data` argument of the callbacks of
`stacktrail_full()`, `stacktrail_pcinfo()` and `stacktrail_syminfo()` points to a
`struct stacktrail_moredata`. Your own pointer is in its `stacktrail_data`:

```c
static int on_frame_more(void *data, uintptr_t pc, const char *filename,
                         int lineno, const char *function) {
  const struct stacktrail_moredata *more = data;
  struct trace *trace = more->stacktrail_data;

  (void)pc;
  fprintf(trace->out, "%s (declared at line %d) at %s:%d\n",
          function != NULL ? function : "???", more->stacktrail_decl_lineno,
          filename != NULL ? filename : "???", lineno);
  return 0;
}
```

Create the state with `STACKTRAIL_FLAG_THREADED | STACKTRAIL_FLAG_MOREDATA` to
combine them. The flag belongs to the state, so all callbacks used with that state must expect the struct.
Error callbacks and `stacktrail_simple()` still get your pointer directly. Copy
what you need: the struct is valid only during the callback.

## Look into another file

A state normally describes the running program. With the flag
`STACKTRAIL_FLAG_FILE_ONLY` (4) it describes one file on disk, which does not
run:

```c
void print_line(const char *path, uintptr_t address) {
  struct trace trace = {.out = stdout, .max_depth = 1000};
  struct stacktrail_state *file =
      stacktrail_create_state(path, STACKTRAIL_FLAG_FILE_ONLY, on_error, NULL);

  if (file != NULL) {
    stacktrail_pcinfo(file, address, on_frame, on_error, &trace);
    stacktrail_syminfo(file, address, on_symbol, on_error, NULL);
    stacktrail_free_state(file, on_error, NULL);
  }
}
```

- **Free the state** with `stacktrail_free_state()` when you are done with the
  file. The names that the callbacks got are invalid then; copy what you still
  need. The state of the running program cannot be freed, and the function
  reports an error for it.
- **The addresses are those in the file**, as `nm` and `addr2line` show them. For
  Windows programs they include the preferred image base. Programs and shared
  objects can be read alike, but not the members of an archive (`.a`).
- **Only this file is read**, together with its separate debug information. The
  modules of the running program do not count, and a missing file is an error.
- **The path is required.** With `NULL`, `stacktrail_create_state()` fails.
- **`stacktrail_full()`, `stacktrail_print()` and `stacktrail_module()` report an
  error**, because the stack and the modules belong to the running program. Keep a
  second state for that.
- **The file must fit the library:** the object file format it was built for
  (see `LIBSTACKTRAIL_PLATFORM` in the README), the byte order of the host and,
  with ELF, the size of its addresses. Of a universal Mach-O file, the
  library reads the first part for its own processor. For a running program it
  reads the part that is loaded, for example arm64e rather than arm64.

## Check for support at compile time

`<libstacktrail/stacktrail_supported.h>` describes the library as it was built. Each
macro is 1 or 0:

| Macro | 1 means | 0 means |
| --- | --- | --- |
| `STACKTRAIL_SUPPORTED` | backtraces should work on this target | the compiler has no unwinder, or the library was built for another object file format |
| `STACKTRAIL_SUPPORTS_THREADS` | `STACKTRAIL_FLAG_THREADED` is allowed | never 0 |
| `STACKTRAIL_SUPPORTS_MOREDATA` | `STACKTRAIL_FLAG_MOREDATA` is allowed | never 0 |
| `STACKTRAIL_SUPPORTS_FILE_ONLY` | `STACKTRAIL_FLAG_FILE_ONLY` is allowed | the target uses the FDPIC ABI |
| `STACKTRAIL_SUPPORTS_DATA` | `stacktrail_syminfo()` also finds variables | it finds functions only: Windows |
| `STACKTRAIL_USES_MALLOC` | the library calls `malloc()`; see [crashes](#print-a-backtrace-when-the-program-crashes) | it gets its memory from `mmap()`, or from `VirtualAlloc()` on Windows |

Check the macro before you use a flag that is not allowed everywhere:

```c
#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>

struct stacktrail_state *open_file(const char *path) {
#if STACKTRAIL_SUPPORTS_FILE_ONLY
  return stacktrail_create_state(path, STACKTRAIL_FLAG_FILE_ONLY, on_error, NULL);
#else
  (void)path;
  return NULL;
#endif
}
```

Check the `STACKTRAIL_SUPPORTS_` macro and not the flag itself: the flags are
constants of an `enum`, which `#if` and `#ifdef` do not see.

`<libstacktrail/version.h>` has the version of the library:
`LIBSTACKTRAIL_VERSION_MAJOR`, `LIBSTACKTRAIL_VERSION_MINOR` and
`LIBSTACKTRAIL_VERSION_PATCH` as numbers for `#if`, and `LIBSTACKTRAIL_VERSION_STR`
as a string.

## Ship without debug information

On ELF systems such as GNU/Linux, you can strip the program and keep its debug
information in a separate file:

```sh
objcopy --only-keep-debug app app.debug
strip -g app
objcopy --add-gnu-debuglink=app.debug app
```

The library looks for `app.debug` beside the program, in its subdirectory
`.debug/`, and below `/usr/lib/debug/`. It also finds files by build ID in
`/usr/lib/debug/.build-id/`. It does not download anything.

If you ship no debug file, use `strip -g` rather than plain `strip`: it keeps
the symbol table, so function names still appear.

On macOS, the library reads the debug information from the `.dSYM` directory
beside the program, which `dsymutil app` creates.

It does not read Mach-O bundles, the file type that `clang -bundle` creates and
that many plugins have. Addresses in a bundle have no names or lines, and the
error callback gets "executable file is not an executable". Build the plugin
with `clang -dynamiclib` if the program that loads it allows that.

## Programs that unload modules

The library keeps what it has read about a shared library or DLL, also after
the program has unloaded it. What follows depends on the system:

- **On GNU/Linux with glibc 2.35 or newer**, a lookup also reads a module that was
  loaded later, for example with `dlopen()`, and notices when another one is at
  the address of an unloaded one. This works in a signal handler, too, but takes
  longer and needs memory: to avoid that, make a lookup for an address in the
  module after loading it. If a file was changed and is loaded again at
  the same address, the names stay those of the old file. Without memory for the new
  module, a lookup finds no names, and the next one tries again. While a lookup runs,
  no other thread may unload the module of the address.
- **With another C library or an older glibc, on macOS, and on Windows without the
  flag THREADED**, a module that is loaded after the first lookup is unknown:
  `stacktrail_module()` gives no name for it. If it is at the address of an
  unloaded one, it can get the names of the old one, on Windows also with
  THREADED.
- **On Windows, a state with the flag THREADED** also knows DLLs that are loaded
  after its first lookup. It reads them at the next one, which takes longer
  then. If there was not enough memory, for example only for the names, later lookups
  read what is missing. A DLL that is unloaded before that is
  not read, so its addresses have no names. Loading and unloading ever new DLLs, or the same one at ever new
  addresses, takes more memory each time.

On Windows, with or without THREADED, the first lookup reports what it has no memory for,
and later ones read it. Only if it cannot read the names of the program itself, the state
stays without any.

A Windows plugin with its own copy of the library can be unloaded: the copy
then no longer follows what is loaded. Its states end with it. Let no thread use one
while the plugin is unloaded, as with any other code of the plugin.

On macOS, let no other thread unload a module during the first call that needs
symbols or line numbers. The system gives the name and the address of a module
in separate calls, so one module could get the address of another.

## Other tools with similar information

These tools show the same kind of information from outside of the program: the
stack of a process, or the function, file and line of an address. Use them to
check a result of the library, or where the program cannot be changed. The
library is for a program that reports its own stack, also on systems where none
of the tools is installed.

| Platform | Function, file and line of an address | Stack of a running process | Symbol table |
| --- | --- | --- | --- |
| GNU/Linux | `addr2line` (GNU Binutils), `eu-addr2line` (elfutils), `llvm-symbolizer` | `gdb`, `lldb`, `eu-stack` (elfutils), `gstack` (comes with GDB on some distributions) | `nm`, `readelf -s` |
| macOS | `atos` | `lldb`, `sample` | `nm` |
| Windows, MinGW programs with DWARF | `addr2line`, `llvm-symbolizer` | `gdb`, `lldb` | `nm` |
| Windows, programs with PDB files | WinDbg and `cdb`: `ln <address>` | WinDbg and `cdb`: `k` | `dumpbin /symbols` for object files |
| *BSD | `addr2line`, `llvm-symbolizer` | `lldb` or `gdb` | `nm`, `readelf -s` |

On Windows, the kind of debug information decides: the library reads only DWARF,
as GCC and Clang write it for MinGW, and WinDbg expects PDB files for Windows
programs.

The usual calls:

```sh
# GNU/Linux: an address in the file, with inlined functions
addr2line -Cfipe ./app 0x11b3

# GNU/Linux: an address as the library reports it, while the program runs
eu-addr2line -f -i -p <pid> 0x654980dca1b3

# GNU/Linux: all stacks of a process
gdb -p <pid> -batch -ex 'thread apply all bt'
eu-stack -i -s -p <pid>

# macOS: an address as the library reports it, with the load address
atos -i -o app.dSYM/Contents/Resources/DWARF/app -l <load address> <address>
```

**Mind the kind of address.** The library reports addresses in memory.
`addr2line` and `llvm-symbolizer` expect the address in the file. For a
position-independent program, a shared library or a DLL, the two differ by the
place where the system loaded the module; on GNU/Linux, `/proc/<pid>/maps` shows
it. `stacktrail_syminfo()` helps as well: the distance of an address from the
start of its symbol is the same in memory and in the file.

Two more differences explain results that do not match:

- For a caller, `stacktrail_full()` and `stacktrail_simple()` report the last byte
  of the call. The stack of a debugger shows the address behind it, where
  execution continues, so it is greater by one.
- Debuggers can find debug information that the library does not read, for
  example `.dwo` files, or download it with debuginfod.

The calls for GNU/Linux, and `addr2line` with a MinGW program, were tried out.
The options of `atos` and the `addr2line` of FreeBSD come from their
manual pages. The other entries for macOS, Windows and the BSDs were
neither run nor looked up for this page; see the manual of the tool.

## Troubleshooting

| Symptom | Cause and remedy |
| --- | --- |
| Function names, but no file and line (or line 0 in your callback) | The code was compiled without `-g`. |
| Only `???` for your own functions | The program was stripped completely. Use `strip -g`, or keep a [debug file](#ship-without-debug-information). |
| File and line, but inlined functions can be missing | The program was compiled with `-gsplit-dwarf`. The library does not read `.dwo` files and takes the names from the symbol table; compile without that option. |
| `???` for a library opened with `dlopen()` | On macOS, and on ELF systems without glibc 2.35 or newer, the library sees only the modules that were loaded when it first read debug information; on Windows, a state sees later ones only with the flag THREADED. Open plugins before the first backtrace there if you can. |
| `???` for a plugin on macOS, and the error "executable file is not an executable" | The plugin is a [Mach-O bundle](#ship-without-debug-information), which the library does not read. Build it with `clang -dynamiclib` if you can. |
| Error callback with `errnum` -1 | There is no usable debug information or symbol table. If `errnum` is greater than 0, it is an `errno` value. |
| An error such as "unrecognized DWARF version", but other functions have lines | A part of the program was built by a compiler whose debug information the library cannot read. Only this part has no lines. |
| Every call reports "failed to read executable information" | The first attempt failed, and the state remembers that. The error of the first call names the cause. |
| A function is missing | The compiler turned its last call into a jump. Compile with `-fno-optimize-sibling-calls` to see it. |
| The error "the backtrace is incomplete" | The stack has more than 4096 frames, usually because of an endless recursion, or the unwinder failed. The innermost frames were reported. A library built with `-DLIBSTACKTRAIL_UNWINDER=compiler` has no such limit, but does not report a failure either. |
| The trace ends too early or is empty | A function has no unwind tables. Compile C code, and on Apple silicon also C++ code with `-fno-exceptions`, with `-funwind-tables` where that is not the default. |
