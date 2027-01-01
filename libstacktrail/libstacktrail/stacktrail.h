// SPDX-FileCopyrightText: 2012-2026 Free Software Foundation, Inc.
// SPDX-FileContributor: Ian Lance Taylor, Google
//
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

/// \file
/// \brief The public interface of the stack backtrace library.

#include <libstacktrail/export.h>

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

// This is a header for C, which has no aliases with using and no enums with a
// base type. clang-tidy asks for them where C++ code includes it.
// NOLINTBEGIN(modernize-use-using,performance-enum-size)

#ifdef __cplusplus
extern "C" {
#endif

/// \brief The backtrace state.
///
/// This struct is intentionally not defined in the public interface.
struct stacktrail_state;

/// \brief The type of the error callback argument to backtrace functions.
///
/// This function, if not NULL, will be called for certain error cases.
///
/// As a special case, \p errnum will be passed as -1 if no debug info can be
/// found for the executable, or if the debug info exists but has an
/// unsupported version, but the function requires debug info (e.g.,
/// stacktrail_full(), stacktrail_pcinfo()). \p msg in this case will be
/// something along the lines of "no debug info". Similarly, \p errnum will be
/// passed as -1 if there is no symbol table, but the function requires a
/// symbol table (e.g., stacktrail_syminfo()). This may be used as a signal that
/// some other approach should be tried.
///
/// An error does not mean that there is no result: if only a part of the debug
/// info cannot be read, such as a unit in an unsupported version, the first
/// lookup reports this once for each module, and goes on with the rest.
/// \param data The argument passed to the function that calls this one.
/// \param msg An error message; the buffer may become invalid after this
/// function returns.
/// \param errnum If greater than 0, an errno value.
typedef void (*stacktrail_error_callback)(void *data, const char *msg,
                                          int errnum);

/// \brief The flags of stacktrail_create_state(), which are combined with `|`.
enum stacktrail_flags {
  /// The state may be accessed by multiple threads simultaneously.
  STACKTRAIL_FLAG_THREADED = 1,
  /// A \ref stacktrail_full_callback and a \ref stacktrail_syminfo_callback get
  /// a struct stacktrail_moredata; the other callbacks are as without the flag.
  STACKTRAIL_FLAG_MOREDATA = 2,
  /// Only the given file is read, not the modules of the running program.
  STACKTRAIL_FLAG_FILE_ONLY = 4
};

/// \brief Creates state information for the backtrace routines.
///
/// This must be called before any of the other routines, and its return value
/// must be passed to all of the other routines.
///
/// \p flags passes flags as bits in an int value:
/// - 1: THREADED (::STACKTRAIL_FLAG_THREADED)
/// - 2: MOREDATA (::STACKTRAIL_FLAG_MOREDATA)
/// - 4: FILE_ONLY (::STACKTRAIL_FLAG_FILE_ONLY)
///
/// If the THREADED flag is set, the state may be accessed by multiple threads
/// simultaneously, and the library will use appropriate atomic operations. If
/// it is not set, the state may only be accessed by one thread at a time.
///
/// If the MOREDATA flag is set, then \ref stacktrail_full_callback and
/// \ref stacktrail_syminfo_callback will not pass the \p data argument as the
/// user-specified value, but will instead pass it as a pointer to a
/// struct stacktrail_moredata. This is a backward compatible approach to
/// getting more data from the various backtrace functions.
///
/// If the FILE_ONLY flag is set, the state describes the file \p filename and
/// not the running program: the modules that the program has loaded are left
/// out, and the addresses are those in the file, as nm and addr2line show
/// them. \p filename must not be NULL, and no other file is tried if it does
/// not exist. Separate files with the debug info of \p filename are still
/// found. stacktrail_full() and stacktrail_print() report an error for such a
/// state, because the addresses of the stack do not belong to the file. The
/// file must have the object file format and the byte order that the library
/// was built for, and with ELF also the size of an address. The
/// header `<libstacktrail/stacktrail_supported.h>` defines
/// STACKTRAIL_SUPPORTS_FILE_ONLY as 1 if the flag may be set.
///
/// Historical note: in previous versions (before July, 2026) the argument
/// \p flags was named THREADED, and passing non-zero for it was documented as
/// doing what setting the THREADED flag does today. In practice all callers
/// passed either 0 or 1, so the new semantics of the flag do not affect users
/// of old versions of the library. However, code that passes the MOREDATA flag
/// must ensure that it is using a new version of the library. The header
/// `<libstacktrail/stacktrail_supported.h>` defines
/// STACKTRAIL_SUPPORTS_MOREDATA as 1 for versions of libstacktrail that support
/// the MOREDATA flag.
///
/// The state is used to cache information that is expensive to recompute.
/// Programs are expected to create a state for the running program at most once
/// and to save the return value for all later calls to backtrace functions: its
/// resources cannot be freed. A state with the FILE_ONLY flag can be freed with
/// stacktrail_free_state().
/// \param filename The path name of the executable file, in a permanent
/// buffer; if it is NULL the library will try system-specific path names,
/// which is an error with the FILE_ONLY flag.
/// \param flags The flags above.
/// \param error_callback Called before returning if an error occurs.
/// \param data Passed to \p error_callback.
/// \return A state pointer on success, NULL on error.
LIBSTACKTRAIL_EXPORT extern struct stacktrail_state *stacktrail_create_state(
    const char *filename, int flags, stacktrail_error_callback error_callback,
    void *data);

/// \brief Frees a state that was created with the FILE_ONLY flag.
///
/// The state must not be used any more, and no other thread may be using it.
/// Names that a callback got from it are invalid afterwards. For a state
/// without the FILE_ONLY flag, this reports an error and changes nothing.
/// \param state The state from stacktrail_create_state(), or NULL, which does
/// nothing.
/// \param error_callback Called if an error occurs.
/// \param data Passed to \p error_callback.
LIBSTACKTRAIL_EXPORT extern void stacktrail_free_state(
    struct stacktrail_state *state, stacktrail_error_callback error_callback,
    void *data);

/// \brief Sets memory aside for later calls, such as a backtrace after the
/// system has run out of memory.
///
/// Later calls take their memory from it, and ask the system only for what does
/// not fit into the rest. So this makes a request less likely, but does not
/// rule it out. Call it after a first backtrace, which needs far more memory
/// than the later ones. If the reserve still has \p size bytes in one piece, or
/// the library has many free blocks of that size, this does nothing; so a
/// program can call it again to fill the reserve up.
/// It must not be called in a signal handler.
///
/// It requires that STACKTRAIL_USES_MALLOC is 0, and a state without the
/// FILE_ONLY flag.
/// \param state The state from stacktrail_create_state().
/// \param size The number of bytes, for example 1 MiB.
/// \param error_callback Called if an error occurs.
/// \param data Passed to \p error_callback.
/// \return 1 on success, 0 on error.
LIBSTACKTRAIL_EXPORT extern int stacktrail_reserve(
    struct stacktrail_state *state, size_t size,
    stacktrail_error_callback error_callback, void *data);

/// \brief The type of the callback argument to stacktrail_full() and
/// stacktrail_pcinfo().
///
/// The buffers \p filename and \p function may become invalid after this
/// function returns.
/// \param data Either the argument passed to stacktrail_full() (if the MOREDATA
/// flag was not set when calling stacktrail_create_state()) or a pointer to a
/// struct stacktrail_moredata.
/// \param pc The program counter.
/// \param filename The name of the file containing \p pc, or NULL if not
/// available.
/// \param lineno The line number in \p filename containing \p pc, or 0 if not
/// available.
/// \param function The name of the function containing \p pc, or NULL if not
/// available. It comes from the symbol table if the debug info lacks it.
/// \return 0 to continue tracing.
typedef int (*stacktrail_full_callback)(void *data, uintptr_t pc,
                                        const char *filename, int lineno,
                                        const char *function);

/// \brief Gets a full stack backtrace.
///
/// A function that was inlined counts as a frame of its own if the debug info
/// describes it. If any call to \p callback returns a non-zero value, the
/// stack backtrace stops; this may be used to limit the number of stack frames
/// desired. This function will make at least one call to either \p callback or
/// \p error_callback. It requires debug info for the executable, and a state
/// without the FILE_ONLY flag.
///
/// If the library was built with unwindtrail, a trace has at most about 4096
/// physical frames. \p error_callback is then called after the last frame, with
/// "the backtrace is incomplete", also if the unwinder failed.
/// \param state The state from stacktrail_create_state().
/// \param skip The number of frames to skip; passing 0 will start the trace
/// with the function calling stacktrail_full(). Skipping all frames is an
/// error. The number should not be negative; if it is, the trace still works,
/// but its first frame is unspecified.
/// \param callback Called for each frame.
/// \param error_callback Called if an error occurs.
/// \param data Passed to the callback routines.
/// \return The first non-zero value returned by \p callback, or 0.
LIBSTACKTRAIL_EXPORT extern int stacktrail_full(
    struct stacktrail_state *state, int skip, stacktrail_full_callback callback,
    stacktrail_error_callback error_callback, void *data);

/// \brief The type of the callback argument to stacktrail_simple().
/// \param data The argument passed to stacktrail_simple().
/// \param pc The program counter.
/// \return 0 to continue tracing.
typedef int (*stacktrail_simple_callback)(void *data, uintptr_t pc);

/// \brief Gets a simple backtrace.
///
/// If any call to \p callback returns a non-zero value, the stack backtrace
/// stops. This function will make at least one call to either \p callback or
/// \p error_callback. It does not require any debug info for the executable.
/// An incomplete trace is reported as by stacktrail_full().
/// \param state The state from stacktrail_create_state().
/// \param skip The number of frames to skip, as in stacktrail_full().
/// \param callback Called for each frame.
/// \param error_callback Called if an error occurs.
/// \param data Passed to the callback routines.
/// \return The first non-zero value returned by \p callback, or 0.
LIBSTACKTRAIL_EXPORT extern int stacktrail_simple(
    struct stacktrail_state *state, int skip,
    stacktrail_simple_callback callback,
    stacktrail_error_callback error_callback, void *data);

/// \brief Prints the current backtrace in a user readable format to a file.
///
/// Each frame is one line, like those of the sanitizers of GCC and Clang: its
/// number, its address, and the function with file and line. Without a line it
/// has the symbol and the offset in it, or "???" without a symbol, and then the
/// module and the address in its file, as from stacktrail_module(). The end
/// marker of the stack is left out. Use stacktrail_full() for another format.
///
/// Any error messages are printed to stderr. This function requires debug info
/// for the executable, and a state without the FILE_ONLY flag. It does not
/// report that writing to \p file has failed: check that with ferror().
/// \param state The state from stacktrail_create_state().
/// \param skip The number of frames to skip, as in stacktrail_full().
/// \param file The file to print to.
LIBSTACKTRAIL_EXPORT extern void stacktrail_print(
    struct stacktrail_state *state, int skip, FILE *file);

/// \brief The type of the callback argument to stacktrail_print_demangled(),
/// which makes the name of a function readable.
///
/// It gets every name that is printed, those of C functions too. The string it
/// returns must stay valid until the next call of the callback or until
/// stacktrail_print_demangled() returns, whichever comes first; the library
/// does not free it.
/// \param data The argument passed to stacktrail_print_demangled().
/// \param name The name as the compiler has written it, never NULL.
/// \return The name to print, or NULL to print \p name unchanged.
typedef const char *(*stacktrail_demangle_callback)(void *data,
                                                    const char *name);

/// \brief Prints the current backtrace like stacktrail_print(), with names
/// that a callback makes readable.
///
/// The library has no demangler: a C++ program can pass one that calls
/// abi::__cxa_demangle(). A signal handler must call neither that function,
/// which allocates memory, nor this one, which calls fprintf() like
/// stacktrail_print(); use stacktrail_full() with a callback that calls write()
/// there.
/// \param state The state from stacktrail_create_state().
/// \param skip The number of frames to skip, as in stacktrail_full().
/// \param file The file to print to.
/// \param demangle Called for each name, or NULL to print all names unchanged.
/// \param data Passed to \p demangle.
LIBSTACKTRAIL_EXPORT extern void stacktrail_print_demangled(
    struct stacktrail_state *state, int skip, FILE *file,
    stacktrail_demangle_callback demangle, void *data);

/// \brief Finds the filename, line number and function name for a program
/// counter in the current program, or in the file of a state with the
/// FILE_ONLY flag.
///
/// This will normally call the callback function exactly once. However, if
/// \p pc happens to describe an inlined call, and the debugging information
/// contains the necessary information, then this may call the callback function
/// multiple times. This will make at least one call to either \p callback or
/// \p error_callback.
/// \param state The state from stacktrail_create_state().
/// \param pc The program counter.
/// \param callback Called with the information.
/// \param error_callback Called if an error occurs.
/// \param data Passed to the callback routines.
/// \return The first non-zero value returned by \p callback, or 0.
LIBSTACKTRAIL_EXPORT extern int stacktrail_pcinfo(
    struct stacktrail_state *state, uintptr_t pc,
    stacktrail_full_callback callback, stacktrail_error_callback error_callback,
    void *data);

/// \brief The type of the callback argument to stacktrail_syminfo().
/// \param data Either the argument passed to stacktrail_syminfo() (if the
/// MOREDATA flag was not set when calling stacktrail_create_state()) or a
/// pointer to a struct stacktrail_moredata.
/// \param pc The argument passed to stacktrail_syminfo().
/// \param symname The name of the symbol for the corresponding code; NULL if
/// no error occurred but the symbol could not be found.
/// \param symval The value of the symbol.
/// \param symsize The size of the symbol.
typedef void (*stacktrail_syminfo_callback)(void *data, uintptr_t pc,
                                            const char *symname,
                                            uintptr_t symval,
                                            uintptr_t symsize);

/// \brief Finds the symbol of a function or variable by an address or program
/// counter in the current program, or in the file of a state with the
/// FILE_ONLY flag.
///
/// This will call either \p callback or \p error_callback exactly once, except
/// that the first use of a state also reads the loaded modules: it calls \p
/// error_callback for each one that cannot be read, and goes on without it. It
/// requires the symbol table but does not require the debug info. Note that if
/// the symbol table is present but \p addr could not be found in the table,
/// \p callback will be called with a NULL symname argument.
/// \param state The state from stacktrail_create_state().
/// \param addr The address.
/// \param callback Called with the name and the value of the symbol.
/// \param error_callback Called if an error occurs.
/// \param data Passed to the callback routines.
/// \return 1 on success, 0 on error.
LIBSTACKTRAIL_EXPORT extern int stacktrail_syminfo(
    struct stacktrail_state *state, uintptr_t addr,
    stacktrail_syminfo_callback callback,
    stacktrail_error_callback error_callback, void *data);

/// \brief The type of the callback argument to stacktrail_module().
/// \param data The argument passed to stacktrail_module(), also with the
/// MOREDATA flag.
/// \param addr The argument passed to stacktrail_module().
/// \param filename The path of the program or the shared library that contains
/// the address, in UTF-8 on Windows; NULL if no module does. It is valid as
/// long as the state.
/// \param file_address The address in that file, as nm and addr2line show it
/// and as a state with the FILE_ONLY flag expects it; 0 without a module.
/// Unlike \p addr, it is the same in every run of the program.
typedef void (*stacktrail_module_callback)(void *data, uintptr_t addr,
                                           const char *filename,
                                           uintptr_t file_address);

/// \brief Finds the module of an address: the program or the shared library
/// that contains it.
///
/// This will call either \p callback or \p error_callback exactly once, except
/// that the first use of a state also reads the loaded modules, as with
/// stacktrail_syminfo(). It requires neither debug info nor a symbol table. It
/// knows the modules that were loaded at the first use of the state. With glibc
/// 2.35 or newer, and on Windows with the THREADED flag, it also knows those
/// loaded later.
/// \param state The state from stacktrail_create_state(), without the
/// FILE_ONLY flag.
/// \param addr The address of a function or a variable, or a program counter.
/// \param callback Called with the module.
/// \param error_callback Called if an error occurs.
/// \param data Passed to the callback routines.
/// \return 1 on success, 0 on error.
LIBSTACKTRAIL_EXPORT extern int stacktrail_module(
    struct stacktrail_state *state, uintptr_t addr,
    stacktrail_module_callback callback,
    stacktrail_error_callback error_callback, void *data);

/// \brief What the \p data argument of \ref stacktrail_full_callback and
/// \ref stacktrail_syminfo_callback points to if the MOREDATA flag is set in
/// the call to stacktrail_create_state().
///
/// The value will only be valid for the lifetime of the callback; the callback
/// may copy the data out but must not save the pointer it receives.
struct stacktrail_moredata {
  /// \brief The version of this struct.
  ///
  /// The current expectation is that the version number will be the number of
  /// fields in the struct. It's possible that future versions of libstacktrail
  /// will add new fields and increment the version number accordingly. There is
  /// no plan to remove fields from this struct. Thus the current value of the
  /// version field will be 4.
  int stacktrail_version;
  /// \brief The data value passed to whatever function is calling the callback
  /// (stacktrail_full(), stacktrail_pcinfo(), or stacktrail_syminfo()).
  void *stacktrail_data;
  /// \brief The DWARF discriminator; zero if there is none.
  ///
  /// See https://wiki.dwarfstd.org/Path_Discriminators.md.
  unsigned int stacktrail_discriminator;
  /// \brief The line number of the start of the function declaration or
  /// definition; 0 if not available.
  int stacktrail_decl_lineno;
};

#ifdef __cplusplus
}  // End extern "C".
#endif

// NOLINTEND(modernize-use-using,performance-enum-size)
