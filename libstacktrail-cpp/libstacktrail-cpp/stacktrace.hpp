// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

/// \file
/// \brief Stack traces with the interface of `std::stacktrace` from C++23.

#include <libstacktrail-cpp/export.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#if __has_include(<version>)
#  include <version>
#endif
#ifdef __cpp_lib_three_way_comparison
#  include <compare>
#endif
#ifdef __cpp_lib_format
#  include <format>
#endif
#ifdef __cpp_lib_memory_resource
#  include <memory_resource>
#endif

namespace stacktrail {

/// \brief A function at an address, with its place in the source code.
struct stacktrace_frame {
  /// \brief The readable name of the function; empty if it is not known.
  std::string description;
  /// \brief The path of the source file; empty if it is not known.
  std::string source_file;
  /// \brief The line in the source file; 0 if it is not known.
  std::uint_least32_t source_line{0};
};

/// \brief A place in the file of the program or of a shared library.
struct module_address {
  /// \brief The path of the file.
  std::string path;
  /// \brief The address in the file, as nm and addr2line show it. It is the
  /// same in every run of the program.
  std::uintptr_t address{0};
};

/// \brief One entry of a stack trace: an address in the running program.
///
/// The functions that look something up read the debug information, the first
/// time also that of all loaded modules. They throw std::bad_alloc if there is
/// not enough memory. What is not known is no error: the result is empty. The
/// handler from set_error_handler() learns about errors, such as missing debug
/// information, but not that an address belongs to no function.
class LIBSTACKTRAIL_CPP_EXPORT stacktrace_entry {
 public:
  /// \brief The type of the address.
  using native_handle_type = std::uintptr_t;

  /// \brief Creates an empty entry.
  constexpr stacktrace_entry() noexcept = default;

  /// \brief Creates an entry from an address, for example one that a signal
  /// handler has saved with stacktrail_simple(). Not in the C++ standard.
  /// \param handle The address, from the same run of the program.
  /// \return The entry.
  [[nodiscard]] static constexpr stacktrace_entry from_native_handle(
      native_handle_type handle) noexcept {
    stacktrace_entry entry;
    entry.handle_ = handle;
    return entry;
  }

  /// \brief The address. For a call, it lies in the calling instruction.
  /// \return The address.
  [[nodiscard]] constexpr native_handle_type native_handle() const noexcept {
    return handle_;
  }

  /// \brief Whether the entry is not empty.
  /// \return False for an empty entry.
  constexpr explicit operator bool() const noexcept {
    return handle_ != empty_handle;
  }

  /// \brief Looks up the function: the innermost one if functions were inlined
  /// at this address, see frames().
  /// \return Its readable name, or an empty string.
  [[nodiscard]] std::string description() const;

  /// \brief Looks up the source file of the function from description().
  /// \return Its path, or an empty string.
  [[nodiscard]] std::string source_file() const;

  /// \brief Looks up the line in source_file().
  /// \return The line, or 0.
  [[nodiscard]] std::uint_least32_t source_line() const;

  /// \brief Looks up all functions at this address: those that the compiler has
  /// inlined, from the inside out, and last the one that contains them. Not in
  /// the C++ standard.
  /// \return The functions; empty if nothing is known.
  [[nodiscard]] std::vector<stacktrace_frame> frames() const;

  /// \brief Finds the program or shared library that contains the address.
  /// Needs no debug information. Not in the C++ standard.
  /// \return The place in its file, or nothing if no module contains it.
  [[nodiscard]] std::optional<module_address> find_module() const;

 private:
  static constexpr native_handle_type empty_handle{
      std::numeric_limits<native_handle_type>::max()};

  native_handle_type handle_{empty_handle};
};

/// \brief Compares the addresses.
/// \param left An entry.
/// \param right Another entry.
/// \return Whether they are the same.
[[nodiscard]] constexpr bool operator==(stacktrace_entry left,
                                        stacktrace_entry right) noexcept {
  return left.native_handle() == right.native_handle();
}

#ifdef __cpp_lib_three_way_comparison
/// \brief Compares the addresses.
/// \param left An entry.
/// \param right Another entry.
/// \return Their order.
[[nodiscard]] constexpr std::strong_ordering operator<=>(
    stacktrace_entry left, stacktrace_entry right) noexcept {
  return left.native_handle() <=> right.native_handle();
}
#else
/// \brief Compares the addresses.
/// \param left An entry.
/// \param right Another entry.
/// \return Whether they differ.
[[nodiscard]] constexpr bool operator!=(stacktrace_entry left,
                                        stacktrace_entry right) noexcept {
  return !(left == right);
}
/// \brief Compares the addresses.
/// \param left An entry.
/// \param right Another entry.
/// \return Whether \p left is less than \p right.
[[nodiscard]] constexpr bool operator<(stacktrace_entry left,
                                       stacktrace_entry right) noexcept {
  return left.native_handle() < right.native_handle();
}
/// \brief Compares the addresses.
/// \param left An entry.
/// \param right Another entry.
/// \return Whether \p left is greater than \p right.
[[nodiscard]] constexpr bool operator>(stacktrace_entry left,
                                       stacktrace_entry right) noexcept {
  return right < left;
}
/// \brief Compares the addresses.
/// \param left An entry.
/// \param right Another entry.
/// \return Whether \p left is not greater than \p right.
[[nodiscard]] constexpr bool operator<=(stacktrace_entry left,
                                        stacktrace_entry right) noexcept {
  return !(right < left);
}
/// \brief Compares the addresses.
/// \param left An entry.
/// \param right Another entry.
/// \return Whether \p left is not less than \p right.
[[nodiscard]] constexpr bool operator>=(stacktrace_entry left,
                                        stacktrace_entry right) noexcept {
  return !(left < right);
}
#endif

namespace details {

// Adds an address to the trace; returns false to stop.
using append_function = bool (*)(void* trace, std::uintptr_t address) noexcept;

// Calls `append` for the callers of the function that calls this one, without
// the first `skip` and at most `max_depth` of them. Returns whether `append`
// always succeeded.
[[nodiscard]] LIBSTACKTRAIL_CPP_EXPORT bool capture(std::size_t skip,
                                                    std::size_t max_depth,
                                                    append_function append,
                                                    void* trace) noexcept;

// The lines of an entry in the text of a trace, the first one with `number`,
// which is raised by the number of lines.
[[nodiscard]] LIBSTACKTRAIL_CPP_EXPORT std::string to_lines(
    stacktrace_entry entry, std::size_t& number);

}  // namespace details

/// \brief A stack trace: a sequence of entries that cannot be changed, the
/// innermost call first.
/// \tparam Allocator The allocator of the entries.
template <typename Allocator>
class basic_stacktrace {
  static_assert(
      std::is_same_v<typename Allocator::value_type, stacktrace_entry>,
      "the allocator must be one for stacktrace_entry");
  using entry_vector = std::vector<stacktrace_entry, Allocator>;

 public:
  /// \brief The type of an entry.
  using value_type = stacktrace_entry;
  /// \brief A reference to an entry.
  using const_reference = const value_type&;
  /// \brief Only for the C++ standard: no function returns it.
  using reference = value_type&;
  /// \brief The iterator, for random access.
  using const_iterator = typename entry_vector::const_iterator;
  /// \brief The same as \ref const_iterator.
  using iterator = const_iterator;
  /// \brief The iterator from the outermost call to the innermost.
  using const_reverse_iterator = std::reverse_iterator<const_iterator>;
  /// \brief The same as \ref const_reverse_iterator.
  using reverse_iterator = const_reverse_iterator;
  /// \brief The type of a distance between iterators.
  using difference_type = typename entry_vector::difference_type;
  /// \brief The type of a size.
  using size_type = typename entry_vector::size_type;
  /// \brief The type of the allocator.
  using allocator_type = Allocator;

  /// \brief Captures the stack of the calling thread. This only collects
  /// addresses; no debug information is read.
  /// \param allocator The allocator.
  /// \return The trace, which begins with the caller of this function. It is
  /// empty if there is not enough memory.
  [[nodiscard, gnu::noinline]] static basic_stacktrace current(
      const allocator_type& allocator = allocator_type()) noexcept {
    // Each of these functions calls capture() itself, which counts on there
    // being one call between it and the caller of current().
    basic_stacktrace trace{allocator};
    if (!details::capture(0, unlimited, &append, &trace)) {
      trace.entries_.clear();
    }
    return trace;
  }

  /// \brief Captures the stack without the innermost entries.
  /// \param skip The number of entries to leave out.
  /// \param allocator The allocator.
  /// \return The trace, as from current().
  [[nodiscard, gnu::noinline]] static basic_stacktrace current(
      size_type skip,
      const allocator_type& allocator = allocator_type()) noexcept {
    basic_stacktrace trace{allocator};
    if (!details::capture(skip, unlimited, &append, &trace)) {
      trace.entries_.clear();
    }
    return trace;
  }

  /// \brief Captures a part of the stack.
  /// \param skip The number of entries to leave out.
  /// \param max_depth The largest number of entries in the trace.
  /// \param allocator The allocator.
  /// \return The trace, as from current().
  [[nodiscard, gnu::noinline]] static basic_stacktrace current(
      size_type skip, size_type max_depth,
      const allocator_type& allocator = allocator_type()) noexcept {
    basic_stacktrace trace{allocator};
    if (!details::capture(skip, max_depth, &append, &trace)) {
      trace.entries_.clear();
    }
    return trace;
  }

  /// \brief Creates an empty trace.
  basic_stacktrace() noexcept(
      std::is_nothrow_default_constructible_v<allocator_type>) = default;

  /// \brief Creates an empty trace.
  /// \param allocator The allocator.
  explicit basic_stacktrace(const allocator_type& allocator) noexcept
      : entries_(allocator) {}

  /// \brief Copies a trace.
  /// \param other The trace.
  /// \param allocator The allocator of the copy.
  basic_stacktrace(const basic_stacktrace& other,
                   const allocator_type& allocator)
      : entries_(other.entries_, allocator) {}

  /// \brief Moves a trace. If the allocators differ, this needs new memory and
  /// can throw.
  /// \param other The trace. What is left in it is not specified.
  /// \param allocator The allocator of the new trace.
  // Its only member is moved, which the check does not count.
  // NOLINTNEXTLINE(cppcoreguidelines-rvalue-reference-param-not-moved)
  basic_stacktrace(basic_stacktrace&& other, const allocator_type& allocator)
      : entries_(std::move(other.entries_), allocator) {}

  /// \brief The allocator.
  /// \return A copy of it.
  [[nodiscard]] allocator_type get_allocator() const noexcept {
    return entries_.get_allocator();
  }

  /// \brief The start of the trace.
  /// \return An iterator to the innermost call.
  [[nodiscard]] const_iterator begin() const noexcept {
    return entries_.begin();
  }
  /// \brief The end of the trace.
  /// \return An iterator behind the outermost call.
  [[nodiscard]] const_iterator end() const noexcept { return entries_.end(); }
  /// \brief The start of the reversed trace.
  /// \return An iterator to the outermost call.
  [[nodiscard]] const_reverse_iterator rbegin() const noexcept {
    return entries_.rbegin();
  }
  /// \brief The end of the reversed trace.
  /// \return An iterator behind the innermost call.
  [[nodiscard]] const_reverse_iterator rend() const noexcept {
    return entries_.rend();
  }
  /// \brief The same as begin().
  /// \return An iterator to the innermost call.
  [[nodiscard]] const_iterator cbegin() const noexcept { return begin(); }
  /// \brief The same as end().
  /// \return An iterator behind the outermost call.
  [[nodiscard]] const_iterator cend() const noexcept { return end(); }
  /// \brief The same as rbegin().
  /// \return An iterator to the outermost call.
  [[nodiscard]] const_reverse_iterator crbegin() const noexcept {
    return rbegin();
  }
  /// \brief The same as rend().
  /// \return An iterator behind the innermost call.
  [[nodiscard]] const_reverse_iterator crend() const noexcept { return rend(); }

  /// \brief Whether the trace has no entry.
  /// \return True if it has none.
  [[nodiscard]] bool empty() const noexcept { return entries_.empty(); }
  /// \brief The number of entries.
  /// \return The number.
  [[nodiscard]] size_type size() const noexcept { return entries_.size(); }
  /// \brief The largest number of entries that a trace can have.
  /// \return The number.
  [[nodiscard]] size_type max_size() const noexcept {
    return entries_.max_size();
  }

  /// \brief An entry, without a check of the index.
  /// \param index The index, less than size().
  /// \return The entry.
  [[nodiscard]] const_reference operator[](size_type index) const {
    return entries_[index];
  }
  /// \brief An entry. Throws std::out_of_range if there is none.
  /// \param index The index.
  /// \return The entry.
  [[nodiscard]] const_reference at(size_type index) const {
    return entries_.at(index);
  }

  /// \brief Exchanges two traces.
  /// \param other The other trace.
  void swap(basic_stacktrace& other) noexcept { entries_.swap(other.entries_); }

 private:
  static constexpr std::size_t unlimited{
      std::numeric_limits<std::size_t>::max()};
  // Enough for most traces, so that these need one allocation.
  static constexpr std::size_t initial_capacity{32};

  static bool append(void* trace, std::uintptr_t address) noexcept {
    auto& entries = static_cast<basic_stacktrace*>(trace)->entries_;
    try {
      if (entries.empty()) {
        // An allocator can have less room.
        entries.reserve(
            std::min<size_type>(initial_capacity, entries.max_size()));
      }
      entries.push_back(stacktrace_entry::from_native_handle(address));
      return true;
    } catch (...) {
      return false;
    }
  }

  entry_vector entries_;
};

/// \brief A stack trace with the default allocator.
using stacktrace = basic_stacktrace<std::allocator<stacktrace_entry>>;

#ifdef __cpp_lib_memory_resource
/// \brief Stack traces whose memory comes from a `std::pmr::memory_resource`.
namespace pmr {

/// \brief A stack trace with a polymorphic allocator.
using stacktrace =
    basic_stacktrace<std::pmr::polymorphic_allocator<stacktrace_entry>>;

}  // namespace pmr
#endif

/// \brief Compares two traces.
/// \param left A trace.
/// \param right Another trace.
/// \return Whether they have the same entries.
template <typename Allocator1, typename Allocator2>
[[nodiscard]] bool operator==(
    const basic_stacktrace<Allocator1>& left,
    const basic_stacktrace<Allocator2>& right) noexcept {
  return std::equal(left.begin(), left.end(), right.begin(), right.end());
}

#ifdef __cpp_lib_three_way_comparison
/// \brief Compares two traces: first their sizes, then the entries.
/// \param left A trace.
/// \param right Another trace.
/// \return Their order.
template <typename Allocator1, typename Allocator2>
[[nodiscard]] std::strong_ordering operator<=>(
    const basic_stacktrace<Allocator1>& left,
    const basic_stacktrace<Allocator2>& right) noexcept {
  if (left.size() != right.size()) {
    return left.size() <=> right.size();
  }
  return std::lexicographical_compare_three_way(left.begin(), left.end(),
                                                right.begin(), right.end());
}
#else
/// \brief Compares two traces.
/// \param left A trace.
/// \param right Another trace.
/// \return Whether they differ.
template <typename Allocator1, typename Allocator2>
[[nodiscard]] bool operator!=(
    const basic_stacktrace<Allocator1>& left,
    const basic_stacktrace<Allocator2>& right) noexcept {
  return !(left == right);
}
/// \brief Compares two traces: first their sizes, then the entries.
/// \param left A trace.
/// \param right Another trace.
/// \return Whether \p left is less than \p right.
template <typename Allocator1, typename Allocator2>
[[nodiscard]] bool operator<(
    const basic_stacktrace<Allocator1>& left,
    const basic_stacktrace<Allocator2>& right) noexcept {
  if (left.size() != right.size()) {
    return left.size() < right.size();
  }
  return std::lexicographical_compare(left.begin(), left.end(), right.begin(),
                                      right.end());
}
/// \brief Compares two traces: first their sizes, then the entries.
/// \param left A trace.
/// \param right Another trace.
/// \return Whether \p left is greater than \p right.
template <typename Allocator1, typename Allocator2>
[[nodiscard]] bool operator>(
    const basic_stacktrace<Allocator1>& left,
    const basic_stacktrace<Allocator2>& right) noexcept {
  return right < left;
}
/// \brief Compares two traces: first their sizes, then the entries.
/// \param left A trace.
/// \param right Another trace.
/// \return Whether \p left is not greater than \p right.
template <typename Allocator1, typename Allocator2>
[[nodiscard]] bool operator<=(
    const basic_stacktrace<Allocator1>& left,
    const basic_stacktrace<Allocator2>& right) noexcept {
  return !(right < left);
}
/// \brief Compares two traces: first their sizes, then the entries.
/// \param left A trace.
/// \param right Another trace.
/// \return Whether \p left is not less than \p right.
template <typename Allocator1, typename Allocator2>
[[nodiscard]] bool operator>=(
    const basic_stacktrace<Allocator1>& left,
    const basic_stacktrace<Allocator2>& right) noexcept {
  return !(left < right);
}
#endif

/// \brief Exchanges two traces.
/// \param left A trace.
/// \param right Another trace.
template <typename Allocator>
void swap(basic_stacktrace<Allocator>& left,
          basic_stacktrace<Allocator>& right) noexcept {
  left.swap(right);
}

/// \brief Describes an entry in one line without a line break: the address, the
/// function, and the file with the line, or the module if there is no line.
/// \param entry The entry.
/// \return The text, for example `0x55d0 in run(int) /src/main.cpp:12`. Without
/// a function, `???` stands for it.
[[nodiscard]] LIBSTACKTRAIL_CPP_EXPORT std::string to_string(
    stacktrace_entry entry);

/// \brief Describes a trace, in the format of stacktrail_print() and of the
/// sanitizers of GCC and Clang.
///
/// Each function has a numbered line of its own, inlined ones too. So there can
/// be more lines than entries.
/// \param trace The trace.
/// \return The text; every line ends with a line break.
template <typename Allocator>
[[nodiscard]] std::string to_string(const basic_stacktrace<Allocator>& trace) {
  std::string text;
  std::size_t number{0};
  for (const stacktrace_entry entry : trace) {
    text += details::to_lines(entry, number);
  }
  return text;
}

/// \brief Writes to_string() of an entry.
/// \param stream The stream.
/// \param entry The entry.
/// \return The stream.
LIBSTACKTRAIL_CPP_EXPORT std::ostream& operator<<(std::ostream& stream,
                                                  stacktrace_entry entry);

/// \brief Writes to_string() of a trace.
/// \param stream The stream.
/// \param trace The trace.
/// \return The stream.
template <typename Allocator>
std::ostream& operator<<(std::ostream& stream,
                         const basic_stacktrace<Allocator>& trace) {
  return stream << to_string(trace);
}

/// \brief The type of a function that is told why something could not be looked
/// up.
/// \param message The reason; valid during the call only.
/// \param error_number An `errno` value, or 0 or -1 if there is none. -1 stands
/// for missing debug information or a missing symbol table.
using error_handler = void (*)(const char* message, int error_number) noexcept;

/// \brief Sets the function that is told about errors. Without one, they are
/// ignored, as by `std::stacktrace` of GCC. Not in the C++ standard.
///
/// Set it before the first lookup, which reports the modules that cannot be
/// read. Any thread may call the handler, also the previous one for a moment
/// after it was replaced, so both must stay valid. A handler may use this
/// library itself, but what fails there calls it again.
/// \param handler The function, or nullptr for none.
/// \return The previous handler.
LIBSTACKTRAIL_CPP_EXPORT error_handler
set_error_handler(error_handler handler) noexcept;

/// \brief Whether functions and lines can be looked up on this system. If not,
/// current() may still work. Not in the C++ standard.
/// \return True if they can.
[[nodiscard]] LIBSTACKTRAIL_CPP_EXPORT bool is_supported() noexcept;

}  // namespace stacktrail

// Not "struct std::hash<...>", which Doxygen does not understand.
namespace std {

/// \brief Hashes an entry.
template <>
struct hash<stacktrail::stacktrace_entry> {
  /// \brief Hashes the address.
  /// \param entry The entry.
  /// \return The hash value.
  [[nodiscard]] std::size_t operator()(
      stacktrail::stacktrace_entry entry) const noexcept {
    return std::hash<std::uintptr_t>{}(entry.native_handle());
  }
};

/// \brief Hashes a trace, for example to count equal ones.
template <typename Allocator>
struct hash<stacktrail::basic_stacktrace<Allocator>> {
  /// \brief Hashes the entries and their order.
  /// \param trace The trace.
  /// \return The hash value.
  [[nodiscard]] std::size_t operator()(
      const stacktrail::basic_stacktrace<Allocator>& trace) const noexcept {
    constexpr std::size_t multiplier{31};
    std::size_t result{trace.size()};
    for (const stacktrail::stacktrace_entry entry : trace) {
      result = result * multiplier +
               std::hash<stacktrail::stacktrace_entry>{}(entry);
    }
    return result;
  }
};

#ifdef __cpp_lib_format
/// \brief Formats an entry like to_string(). Takes the format of a string, for
/// example `{:>80}`.
template <>
struct formatter<stacktrail::stacktrace_entry> : std::formatter<std::string> {
  /// \brief Writes the text.
  /// \param entry The entry.
  /// \param context The context.
  /// \return The end of the output.
  template <typename Context>
  auto format(stacktrail::stacktrace_entry entry, Context& context) const {
    return std::formatter<std::string>::format(stacktrail::to_string(entry),
                                               context);
  }
};

/// \brief Formats a trace like to_string(), only as `{}`.
template <typename Allocator>
struct formatter<stacktrail::basic_stacktrace<Allocator>> {
  /// \brief Reads the format, which must be empty.
  /// \param context The context.
  /// \return The end of the format.
  constexpr auto parse(std::format_parse_context& context) {
    if (context.begin() != context.end() && *context.begin() != '}') {
      throw std::format_error("a stack trace has no format options");
    }
    return context.begin();
  }
  /// \brief Writes the text.
  /// \param trace The trace.
  /// \param context The context.
  /// \return The end of the output.
  template <typename Context>
  auto format(const stacktrail::basic_stacktrace<Allocator>& trace,
              Context& context) const {
    return std::ranges::copy(stacktrail::to_string(trace), context.out()).out;
  }
};
#endif

}  // namespace std
