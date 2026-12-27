#pragma once

// The platform-specific parts of the event loop, implemented by terminal_posix.cpp and
// terminal_windows.cpp

#include <cutty/ansi/events.hpp>

#include <chrono>
#include <memory>
#include <optional>
#include <string>

namespace cutty::ansi::detail
{
struct terminal_input
{
    std::string bytes;
    bool wakeup = false;
    bool resized = false;
    bool closed = false;
};

// Waits for something to happen, or for the timeout if there is one.
// This can return early with nothing.
terminal_input wait_for_input(waker *w, std::optional<std::chrono::milliseconds> timeout);

// If the input is a terminal, as opposed to a file
bool is_input_terminal();

// Puts the terminal input into raw mode, and restores it afterwards
class raw_mode
{
  public:
    raw_mode();
    ~raw_mode();
    raw_mode(const raw_mode &) = delete;
    raw_mode &operator=(const raw_mode &) = delete;

  private:
    struct impl;
    std::unique_ptr<impl> m_impl;
};
} // namespace cutty::ansi::detail
