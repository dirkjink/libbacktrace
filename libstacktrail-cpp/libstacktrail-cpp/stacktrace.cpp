// SPDX-FileCopyrightText: 2026 dirkjink
//
// SPDX-License-Identifier: BSD-3-Clause

#include <libstacktrail-cpp/stacktrace.hpp>

#include <libstacktrail-cpp/private/demangle.hpp>

#include <libstacktrail/stacktrail.h>
#include <libstacktrail/stacktrail_supported.h>

#include <atomic>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iterator>
#include <limits>
#include <new>
#include <optional>
#include <ostream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace stacktrail {

namespace {

// No callback may throw: the exception would have to pass through the C code of
// libstacktrail. The callbacks keep it, and rethrow() throws it afterwards.
class callback_error {
 public:
  // Keeps the exception that is being handled.
  void keep() noexcept { error_ = std::current_exception(); }

  void rethrow() const {
    if (error_) {
      std::rethrow_exception(error_);
    }
  }

 private:
  std::exception_ptr error_;
};

// Replaces the error handler if there is a `replacement`, and returns the one
// before. The function and its pointer must always belong together, so a lock
// protects them. It is held for two copies only, never while a handler runs.
//
// std::mutex would do, but locking it can throw, and on some systems it is
// destroyed at the end of the program, when a destructor may still need a
// trace.
error_handler_registration exchange_error_handler(
    const error_handler_registration* replacement) noexcept {
  static std::atomic_flag is_locked = ATOMIC_FLAG_INIT;
  static error_handler_registration current;
  while (is_locked.test_and_set(std::memory_order_acquire)) {
    std::this_thread::yield();
  }
  const error_handler_registration previous{current};
  if (replacement != nullptr) {
    current = *replacement;
  }
  is_locked.clear(std::memory_order_release);
  return previous;
}

void on_error([[maybe_unused]] void* data, const char* message,
              int error_number) noexcept {
  const error_handler_registration current{exchange_error_handler(nullptr)};
  if (current.handler != nullptr) {
    current.handler(current.data, message, error_number);
  }
}

// The state for the whole program, created at the first use, or nullptr if
// there is not enough memory; then the next use tries again. It cannot be
// freed.
//
// The initializer of a static variable would be simpler. But the error handler
// may use this library, and must not come back into an initializer that still
// runs.
stacktrail_state* program_state() noexcept {
  static std::atomic<stacktrail_state*> shared{nullptr};
  stacktrail_state* state{shared.load(std::memory_order_acquire)};
  if (state != nullptr) {
    return state;
  }
  stacktrail_state* const created{stacktrail_create_state(
      nullptr, STACKTRAIL_FLAG_THREADED, &on_error, nullptr)};
  // If two threads come here at once, one of the two states is lost. It has not
  // read anything yet, so that is little memory.
  if (created != nullptr &&
      shared.compare_exchange_strong(state, created, std::memory_order_acq_rel,
                                     std::memory_order_acquire)) {
    return created;
  }
  // The one of the other thread, if there is one.
  return created != nullptr ? state : shared.load(std::memory_order_acquire);
}

// The same for the functions that report the lack of memory.
stacktrail_state& required_program_state() {
  stacktrail_state* const state{program_state()};
  if (state == nullptr) {
    throw std::bad_alloc{};
  }
  return *state;
}

struct frames_result {
  callback_error error;
  std::vector<stacktrace_frame> frames;
  bool innermost_only{false};
};

int on_frame(void* data, [[maybe_unused]] std::uintptr_t address,
             const char* file, int line, const char* function) noexcept {
  auto& result = *static_cast<frames_result*>(data);
  if (file == nullptr && function == nullptr) {
    return 0;
  }
  try {
    result.frames.push_back(
        {function == nullptr ? std::string{} : details::demangle(function),
         file == nullptr ? std::string{} : std::string{file},
         line > 0 ? static_cast<std::uint_least32_t>(line) : 0, std::nullopt});
    return result.innermost_only ? 1 : 0;
  } catch (...) {
    result.error.keep();
    return 1;
  }
}

struct symbol_result {
  callback_error error;
  // Empty if there is no symbol.
  std::string name;
  std::uintptr_t offset{0};
};

void on_symbol(void* data, std::uintptr_t address, const char* name,
               std::uintptr_t value,
               [[maybe_unused]] std::uintptr_t size) noexcept {
  auto& result = *static_cast<symbol_result*>(data);
  if (name == nullptr) {
    return;
  }
  try {
    result.name = details::demangle(name);
    result.offset = address - value;
  } catch (...) {
    result.error.keep();
  }
}

symbol_result find_symbol(stacktrace_entry entry) {
  symbol_result result;
  if (entry) {
    stacktrail_syminfo(&required_program_state(), entry.native_handle(),
                       &on_symbol, &on_error, &result);
    result.error.rethrow();
  }
  return result;
}

stacktrace_frame innermost(std::vector<stacktrace_frame> frames) {
  return frames.empty() ? stacktrace_frame{} : std::move(frames.front());
}

// The functions from the debug information.
std::vector<stacktrace_frame> find_debug_frames(stacktrace_entry entry,
                                                bool innermost_only) {
  frames_result result;
  result.innermost_only = innermost_only;
  if (entry) {
    stacktrail_pcinfo(&required_program_state(), entry.native_handle(),
                      &on_frame, &on_error, &result);
    result.error.rethrow();
  }
  return std::move(result.frames);
}

// The innermost function. Without debug information, the symbol table may know
// the name.
stacktrace_frame find_innermost(stacktrace_entry entry) {
  std::vector<stacktrace_frame> frames{find_debug_frames(entry, true)};
  if (frames.empty()) {
    return {find_symbol(entry).name, {}, 0, std::nullopt};
  }
  return innermost(std::move(frames));
}

struct module_result {
  callback_error error;
  std::optional<module_address> module_found;
};

void on_module(void* data, [[maybe_unused]] std::uintptr_t address,
               const char* path, std::uintptr_t file_address) noexcept {
  auto& result = *static_cast<module_result*>(data);
  if (path == nullptr) {
    return;
  }
  try {
    result.module_found = module_address{path, file_address};
  } catch (...) {
    result.error.keep();
  }
}

std::string to_hex(std::uintptr_t value) {
  constexpr int base{16};
  // Two digits for each byte.
  std::string digits(2 * sizeof value, '\0');
  const std::to_chars_result result{std::to_chars(
      digits.data(),
      std::next(digits.data(), static_cast<std::ptrdiff_t>(digits.size())),
      value, base)};
  digits.resize(static_cast<std::size_t>(result.ptr - digits.data()));
  return "0x" + digits;
}

// The offset in the symbol, and the module.
std::string describe_symbol(stacktrace_entry entry,
                            const symbol_result& symbol) {
  std::string text{to_hex(entry.native_handle()) + " in "};
  text +=
      symbol.name.empty() ? "???" : symbol.name + '+' + to_hex(symbol.offset);
  if (const std::optional<module_address> found{entry.find_module()}) {
    text += " (" + found->path + '+' + to_hex(found->address) + ')';
  }
  return text;
}

// The function and its place, as stacktrail_print() writes it: without a line,
// the offset in the symbol says more than the file, unless `frame` is another
// function, such as an inlined one.
std::string describe(stacktrace_entry entry, const stacktrace_frame& frame) {
  if (frame.source_file.empty() || frame.source_line == 0) {
    const symbol_result symbol{find_symbol(entry)};
    if (frame.source_file.empty() ||
        (!symbol.name.empty() &&
         (frame.description.empty() || frame.description == symbol.name))) {
      return describe_symbol(entry, symbol);
    }
  }
  return to_hex(entry.native_handle()) + " in " +
         (frame.description.empty() ? "???" : frame.description) + ' ' +
         frame.source_file + ':' + std::to_string(frame.source_line);
}

struct capture_request {
  std::size_t remaining;
  details::append_function append;
  void* trace;
  bool failed;
};

int on_address(void* data, std::uintptr_t address) noexcept {
  auto& request = *static_cast<capture_request*>(data);
  // The last address can be the end marker of the stack, which is no function.
  if (request.remaining == 0 ||
      !stacktrace_entry::from_native_handle(address)) {
    return 1;
  }
  --request.remaining;
  request.failed = !request.append(request.trace, address);
  return request.failed ? 1 : 0;
}

}  // namespace

std::string stacktrace_entry::description() const {
  return find_innermost(*this).description;
}

std::string stacktrace_entry::source_file() const {
  return find_innermost(*this).source_file;
}

std::uint_least32_t stacktrace_entry::source_line() const {
  return find_innermost(*this).source_line;
}

std::vector<stacktrace_frame> stacktrace_entry::frames() const {
  std::vector<stacktrace_frame> frames{find_debug_frames(*this, false)};
  if (symbol_result symbol{find_symbol(*this)}; !symbol.name.empty()) {
    if (frames.empty()) {
      frames.push_back({std::move(symbol.name), {}, 0, std::nullopt});
    }
    // The last function contains the others, and so the address.
    frames.back().symbol_offset = symbol.offset;
  }
  return frames;
}

std::optional<module_address> stacktrace_entry::find_module() const {
  module_result result;
  if (*this) {
    stacktrail_module(&required_program_state(), handle_, &on_module, &on_error,
                      &result);
    result.error.rethrow();
  }
  return std::move(result.module_found);
}

namespace details {

// Not inlined, and not left by a tail call: capture() and the function that
// calls it are the two frames that are skipped.
[[gnu::noinline]] bool capture(std::size_t skip, std::size_t max_depth,
                               append_function append, void* trace) noexcept {
  constexpr std::size_t own_frames{2};
  constexpr std::size_t max_skip{std::numeric_limits<int>::max()};
  stacktrail_state* const state{program_state()};
  if (state == nullptr) {
    return false;
  }
  if (max_depth == 0 || skip > max_skip - own_frames) {
    return true;
  }
  capture_request request{max_depth, append, trace, false};
  stacktrail_simple(state, static_cast<int>(skip + own_frames), &on_address,
                    &on_error, &request);
  return !request.failed;
}

std::string to_lines(stacktrace_entry entry, std::size_t& number) {
  std::string text;
  const auto add_line = [&text, &number](const std::string& description) {
    text += "    #" + std::to_string(number) + ' ' + description + '\n';
    ++number;
  };
  std::vector<stacktrace_frame> frames{find_debug_frames(entry, false)};
  if (frames.empty()) {
    frames.emplace_back();
  }
  for (const stacktrace_frame& frame : frames) {
    add_line(describe(entry, frame));
  }
  return text;
}

}  // namespace details

std::string to_string(stacktrace_entry entry) {
  if (!entry) {
    return "???";
  }
  return describe(entry, innermost(find_debug_frames(entry, true)));
}

std::ostream& operator<<(std::ostream& stream, stacktrace_entry entry) {
  return stream << to_string(entry);
}

error_handler_registration set_error_handler(error_handler handler,
                                             void* data) noexcept {
  const error_handler_registration replacement{handler, data};
  return exchange_error_handler(&replacement);
}

bool is_supported() noexcept { return STACKTRAIL_SUPPORTED != 0; }

}  // namespace stacktrail
