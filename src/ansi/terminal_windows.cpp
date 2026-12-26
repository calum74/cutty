#include "terminal.hpp"

#include <cutty/ansi/raw.hpp>

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <system_error>
#include <utility>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace ancy = cutty::ansi;

namespace
{
HANDLE input_handle()
{
    return GetStdHandle(STD_INPUT_HANDLE);
}

HANDLE output_handle()
{
    return GetStdHandle(STD_OUTPUT_HANDLE);
}

std::string to_utf8(const std::wstring &str)
{
    if (str.empty())
        return {};
    int size = WideCharToMultiByte(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), nullptr, 0, nullptr, nullptr);
    std::string result(size, 0);
    WideCharToMultiByte(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), result.data(), size, nullptr, nullptr);
    return result;
}

// Restores the console when the program exits
class console_output
{
  public:
    console_output()
    {
        m_is_console = GetConsoleMode(output_handle(), &m_old_mode);
        if (m_is_console)
        {
            m_old_code_page = GetConsoleOutputCP();
            SetConsoleOutputCP(CP_UTF8);
            SetConsoleMode(output_handle(),
                           m_old_mode | ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
        }
    }

    ~console_output()
    {
        if (m_is_console)
        {
            std::cout.flush();
            SetConsoleMode(output_handle(), m_old_mode);
            SetConsoleOutputCP(m_old_code_page);
        }
    }

  private:
    bool m_is_console;
    DWORD m_old_mode = 0;
    UINT m_old_code_page = 0;
};
} // namespace

class ancy::waker::impl
{
  public:
    impl() : event(CreateEventW(nullptr, FALSE, FALSE, nullptr))
    {
        if (!event)
            throw std::system_error(GetLastError(), std::system_category(), "CreateEvent");
    }

    ~impl()
    {
        CloseHandle(event);
    }

    HANDLE event; // Resets automatically
};

ancy::waker::waker() : m_impl(std::make_unique<impl>())
{
}

ancy::waker::~waker() = default;

void ancy::waker::notify()
{
    SetEvent(m_impl->event);
}

ancy::waker::impl &ancy::waker::get_impl()
{
    return *m_impl;
}

bool ancy::detail::is_input_terminal()
{
    DWORD mode;
    return GetConsoleMode(input_handle(), &mode);
}

ancy::detail::terminal_input ancy::detail::wait_for_input(waker *w, std::optional<std::chrono::milliseconds> timeout)
{
    terminal_input result;

    if (!is_input_terminal())
    {
        // Pipes and files can't be waited for
        result.closed = true;
        return result;
    }

    HANDLE handles[2] = {input_handle(), w ? w->get_impl().event : nullptr};
    DWORD milliseconds = timeout ? static_cast<DWORD>(std::max<long long>(timeout->count(), 0)) : INFINITE;
    auto wait = WaitForMultipleObjects(w ? 2 : 1, handles, FALSE, milliseconds);
    if (wait == WAIT_FAILED)
        throw std::system_error(GetLastError(), std::system_category(), "WaitForMultipleObjects");

    // Waiting reports the first handle and resets it, so check the other one separately
    if (w)
        result.wakeup = wait == WAIT_OBJECT_0 + 1 || WaitForSingleObject(handles[1], 0) == WAIT_OBJECT_0;

    DWORD available = 0;
    if (!GetNumberOfConsoleInputEvents(handles[0], &available))
    {
        result.closed = true;
        return result;
    }

    if (available > 0)
    {
        INPUT_RECORD records[256];
        DWORD count = 0;
        if (!ReadConsoleInputW(handles[0], records, 256, &count))
        {
            result.closed = true;
            return result;
        }

        // The first half of a surrogate pair, when it is split between reads
        static wchar_t high_surrogate = 0;
        std::wstring text;
        if (high_surrogate)
            text += std::exchange(high_surrogate, wchar_t{0});

        for (DWORD i = 0; i < count; ++i)
        {
            const auto &record = records[i];
            if (record.EventType == WINDOW_BUFFER_SIZE_EVENT)
            {
                result.resized = true;
            }
            else if (record.EventType == KEY_EVENT && record.Event.KeyEvent.bKeyDown)
            {
                // Escape sequences also arrive as key events
                if (auto ch = record.Event.KeyEvent.uChar.UnicodeChar)
                    text.append(std::max<WORD>(record.Event.KeyEvent.wRepeatCount, 1), ch);
            }
        }

        if (!text.empty() && IS_HIGH_SURROGATE(text.back()))
        {
            high_surrogate = text.back();
            text.pop_back();
        }
        result.bytes = to_utf8(text);
    }

    return result;
}

struct ancy::detail::raw_mode::impl
{
    bool is_terminal;
    DWORD old_mode = 0;
};

ancy::detail::raw_mode::raw_mode() : m_impl(std::make_unique<impl>())
{
    enable_ansi_output();
    m_impl->is_terminal = GetConsoleMode(input_handle(), &m_impl->old_mode);
    if (m_impl->is_terminal)
    {
        // ENABLE_EXTENDED_FLAGS without ENABLE_QUICK_EDIT_MODE stops the console from using
        // the mouse to select text.
        SetConsoleMode(input_handle(), ENABLE_VIRTUAL_TERMINAL_INPUT | ENABLE_WINDOW_INPUT | ENABLE_EXTENDED_FLAGS);
        FlushConsoleInputBuffer(input_handle());
    }
}

ancy::detail::raw_mode::~raw_mode()
{
    if (m_impl->is_terminal)
    {
        FlushConsoleInputBuffer(input_handle());
        SetConsoleMode(input_handle(), m_impl->old_mode);
    }
}

void ancy::enable_ansi_output()
{
    static console_output output;
}

ancy::size ancy::get_terminal_size()
{
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (!GetConsoleScreenBufferInfo(output_handle(), &info))
        throw std::runtime_error("Failed to get terminal size");

    return {info.srWindow.Right - info.srWindow.Left + 1, info.srWindow.Bottom - info.srWindow.Top + 1};
}

double ancy::get_cell_aspect(double fallback)
{
    // The console reports a font size, but it's not the font used by Windows Terminal
    return fallback;
}
