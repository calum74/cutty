#include "terminal.hpp"

#include <cutty/ansi/raw.hpp>

#include <cerrno>
#include <stdexcept>
#include <system_error>

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

namespace ancy = cutty::ansi;

namespace
{
// A non-blocking pipe, which can be written to from other threads and signal handlers
class wakeup_pipe
{
  public:
    wakeup_pipe()
    {
        if (pipe(m_fds) == -1)
            throw std::system_error(errno, std::generic_category(), "pipe");
        for (int fd : m_fds)
        {
            fcntl(fd, F_SETFL, O_NONBLOCK);
            fcntl(fd, F_SETFD, FD_CLOEXEC);
        }
    }

    ~wakeup_pipe()
    {
        close(m_fds[0]);
        close(m_fds[1]);
    }

    wakeup_pipe(const wakeup_pipe &) = delete;
    wakeup_pipe &operator=(const wakeup_pipe &) = delete;

    void notify()
    {
        const char value = 1;
        // This only fails if the pipe is full, in which case there is already a notification
        [[maybe_unused]] auto n = write(m_fds[1], &value, 1);
    }

    void clear()
    {
        char buffer[64];
        while (read(m_fds[0], buffer, sizeof buffer) > 0)
        {
        }
    }

    int read_fd() const
    {
        return m_fds[0];
    }

  private:
    int m_fds[2];
};

wakeup_pipe &resize_pipe()
{
    static wakeup_pipe p;
    return p;
}

void on_sigwinch(int)
{
    int old_errno = errno;
    resize_pipe().notify();
    errno = old_errno;
}
} // namespace

class ancy::waker::impl
{
  public:
    wakeup_pipe pipe;
};

ancy::waker::waker() : m_impl(std::make_unique<impl>())
{
}

ancy::waker::~waker() = default;

void ancy::waker::notify()
{
    m_impl->pipe.notify();
}

ancy::waker::impl &ancy::waker::get_impl()
{
    return *m_impl;
}

bool ancy::detail::is_input_terminal()
{
    return isatty(STDIN_FILENO);
}

ancy::detail::terminal_input ancy::detail::wait_for_input(waker *w, std::optional<std::chrono::milliseconds> timeout)
{
    terminal_input result;

    // poll() ignores negative descriptors
    pollfd fds[3] = {{.fd = STDIN_FILENO, .events = POLLIN},
                     {.fd = resize_pipe().read_fd(), .events = POLLIN},
                     {.fd = w ? w->get_impl().pipe.read_fd() : -1, .events = POLLIN}};

    int n = poll(fds, 3, timeout ? static_cast<int>(timeout->count()) : -1);
    if (n == -1)
    {
        if (errno != EINTR)
            throw std::system_error(errno, std::generic_category(), "poll");
        return result;
    }

    if (fds[1].revents)
    {
        resize_pipe().clear();
        result.resized = true;
    }

    if (fds[2].revents)
    {
        w->get_impl().pipe.clear();
        result.wakeup = true;
    }

    if (fds[0].revents)
    {
        char buffer[1024];
        auto count = read(STDIN_FILENO, buffer, sizeof buffer);
        if (count > 0)
            result.bytes.assign(buffer, count);
        else if (count == 0 || (errno != EINTR && errno != EAGAIN))
            result.closed = true;
    }

    return result;
}

struct ancy::detail::raw_mode::impl
{
    bool is_terminal;
    termios old_settings;
    struct sigaction old_action;
};

ancy::detail::raw_mode::raw_mode() : m_impl(std::make_unique<impl>())
{
    m_impl->is_terminal = tcgetattr(STDIN_FILENO, &m_impl->old_settings) == 0;
    if (m_impl->is_terminal)
    {
        termios raw = m_impl->old_settings;
        cfmakeraw(&raw);
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
    }

    // Create the pipe before the signal handler needs it
    resize_pipe().clear();
    struct sigaction action = {};
    action.sa_handler = on_sigwinch;
    action.sa_flags = SA_RESTART;
    sigemptyset(&action.sa_mask);
    sigaction(SIGWINCH, &action, &m_impl->old_action);
}

ancy::detail::raw_mode::~raw_mode()
{
    sigaction(SIGWINCH, &m_impl->old_action, nullptr);
    if (m_impl->is_terminal)
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &m_impl->old_settings);
}

void ancy::enable_ansi_output()
{
}

ancy::size ancy::get_terminal_size()
{
    winsize ws{};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == -1)
        throw std::runtime_error("Failed to get terminal size");

    return {ws.ws_col, ws.ws_row};
}

double ancy::get_cell_aspect(double fallback)
{
    winsize ws{};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == -1 || !ws.ws_col || !ws.ws_row || !ws.ws_xpixel || !ws.ws_ypixel)
        return fallback;

    return (double(ws.ws_ypixel) / ws.ws_row) / (double(ws.ws_xpixel) / ws.ws_col);
}
