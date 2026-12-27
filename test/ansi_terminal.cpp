// Runs the event loop in a pseudo-terminal, with this program acting as the terminal

#include <cutty/ansi.hpp>
#include <cutty/test.hpp>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <thread>

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

namespace cy = cutty;
namespace ancy = cy::ansi;

using namespace std::chrono_literals;

namespace
{
// Replaces stdin and stdout with a terminal, and replies to requests for the cursor position
class fake_terminal
{
  public:
    fake_terminal()
    {
        std::cout.flush();
        m_terminal = posix_openpt(O_RDWR | O_NOCTTY);
        cy::check(m_terminal != -1 && grantpt(m_terminal) == 0 && unlockpt(m_terminal) == 0, "Failed to open terminal");
        m_client = open(ptsname(m_terminal), O_RDWR | O_NOCTTY);
        cy::check(m_client != -1, "Failed to open client");
        set_size(20, 5);

        m_stdin = dup(STDIN_FILENO);
        m_stdout = dup(STDOUT_FILENO);
        dup2(m_client, STDIN_FILENO);
        dup2(m_client, STDOUT_FILENO);
        tcgetattr(STDIN_FILENO, &m_settings);

        m_reader = std::jthread([this](std::stop_token stop) { read_output(stop); });
    }

    ~fake_terminal()
    {
        std::cout.flush();
        m_reader.request_stop();
        m_reader.join();
        dup2(m_stdin, STDIN_FILENO);
        dup2(m_stdout, STDOUT_FILENO);
        for (int fd : {m_terminal, m_client, m_stdin, m_stdout})
            close(fd);
    }

    void send(std::string_view str)
    {
        cy::check(write(m_terminal, str.data(), str.size()) == ssize_t(str.size()), "Failed to write");
    }

    void set_size(unsigned short w, unsigned short h)
    {
        winsize ws{.ws_row = h,
                   .ws_col = w,
                   .ws_xpixel = static_cast<unsigned short>(w * 10),
                   .ws_ypixel = static_cast<unsigned short>(h * 25)};
        ioctl(m_terminal, TIOCSWINSZ, &ws);
    }

    void resize(unsigned short w, unsigned short h)
    {
        set_size(w, h);
        // This isn't the controlling terminal, so doesn't send the signal
        kill(getpid(), SIGWINCH);
    }

    bool is_restored() const
    {
        termios now;
        tcgetattr(STDIN_FILENO, &now);
        return now.c_lflag == m_settings.c_lflag && now.c_oflag == m_settings.c_oflag;
    }

    int unread_input() const
    {
        // Leave canonical mode, otherwise only whole lines are counted
        termios raw = m_settings;
        cfmakeraw(&raw);
        tcsetattr(STDIN_FILENO, TCSANOW, &raw);
        int n = 0;
        ioctl(STDIN_FILENO, FIONREAD, &n);
        return n;
    }

  private:
    void read_output(std::stop_token stop)
    {
        std::string tail;
        while (!stop.stop_requested())
        {
            pollfd p{.fd = m_terminal, .events = POLLIN};
            if (poll(&p, 1, 10) <= 0)
                continue;
            char buffer[1024];
            auto n = read(m_terminal, buffer, sizeof buffer);
            if (n <= 0)
                continue;
            tail.append(buffer, n);
            for (auto i = tail.find("\x1b[6n"); i != std::string::npos; i = tail.find("\x1b[6n"))
            {
                // Something else can arrive before the reply
                send("\x1b[<35;9;9M\x1b[3;1R");
                tail.erase(0, i + 4);
            }
            if (tail.size() > 3)
                tail.erase(0, tail.size() - 3);
        }
    }

    int m_terminal, m_client, m_stdin, m_stdout;
    termios m_settings;
    std::jthread m_reader;
};

// Fails instead of hanging if the event loop doesn't exit
class watchdog
{
  public:
    watchdog()
    {
        alarm(20);
    }
    ~watchdog()
    {
        alarm(0);
    }
};
} // namespace

void test_input()
{
    watchdog w;
    fake_terminal terminal;
    std::vector<ancy::event> events;
    terminal.is_restored();

    std::jthread sender([&] {
        std::this_thread::sleep_for(200ms);
        terminal.send("a\x1b[<64;4;5M");
        terminal.send("\x1b"); // On its own, so is the ESC key
        std::this_thread::sleep_for(200ms);
        terminal.send("q");
    });

    ancy::run([&](const ancy::event &e) {
        events.push_back(e);
        return ancy::event_return{e.key == 'q'};
    });

    cy::check_equal(events.size(), 4u);
    cy::check_equal(events[0].key, 'a');
    cy::check(events[1].is_mouse_scroll());
    // Relative to the cursor, which is at column 1, row 3
    cy::check_equal(events[1].x, 3);
    cy::check_equal(events[1].y, 2);
    cy::check_equal(events[2].key, int(ancy::ESC));
    cy::check(terminal.is_restored());
    cy::check_equal(terminal.unread_input(), 0);
}

void test_timer_is_not_delayed()
{
    // Other events used to restart the timer
    watchdog w;
    fake_terminal terminal;
    int timers = 0, wakeups = 0;
    ancy::waker waker;
    std::jthread sender([&](std::stop_token stop) {
        while (!stop.stop_requested())
        {
            waker.notify();
            std::this_thread::sleep_for(5ms);
        }
    });

    ancy::run(
        [&](const ancy::event &e) {
            timers += e.is_timer();
            wakeups += e.is_wakeup();
            return ancy::event_return{timers == 3 || wakeups > 1000, 50ms};
        },
        50ms, {}, &waker);
    cy::check_equal(timers, 3);
    cy::check(wakeups > 3);
}

void test_resize()
{
    watchdog w;
    fake_terminal terminal;
    ancy::size size;
    {
        ancy::window window;
        cy::check(window.dimensions() == ancy::size{20, 5});
        cy::check_equal(ancy::get_cell_aspect(), 2.5);

        ancy::resize_command resize(window, [&](ancy::size s) {
            size = s;
            // The new area can be drawn to
            window.put({.ch = 'x'}, {29, 9});
            window.quit();
        });
        std::jthread sender([&] {
            std::this_thread::sleep_for(200ms);
            terminal.resize(30, 10);
        });
        window.run();
        cy::check(window.dimensions() == ancy::size{30, 10});
    }
    cy::check(size == ancy::size{30, 10});
}

void test_post()
{
    watchdog w;
    fake_terminal terminal;
    ancy::window window({10, 2});
    int count = 0; // Not atomic, because it is only used by the event loop
    std::thread::id loop_thread;

    std::vector<std::jthread> threads;
    for (int t = 0; t < 4; ++t)
    {
        threads.emplace_back([&] {
            for (int i = 0; i < 100; ++i)
            {
                window.post([&] {
                    loop_thread = std::this_thread::get_id();
                    if (++count == 400)
                        window.quit();
                });
            }
        });
    }
    window.run();
    cy::check_equal(count, 400);
    cy::check(loop_thread == std::this_thread::get_id());
}

void test_quit_from_thread()
{
    watchdog w;
    fake_terminal terminal;
    ancy::window window({10, 2});
    std::jthread t([&] {
        std::this_thread::sleep_for(50ms);
        window.quit();
    });
    window.run();
    cy::check(window.has_quit());

    // Returns immediately after quitting
    auto start = std::chrono::steady_clock::now();
    window.sleep_for(10s);
    cy::check(std::chrono::steady_clock::now() - start < 1s);
}

void test_interrupt_stops_threads()
{
    watchdog w;
    fake_terminal terminal;
    ancy::window window({10, 2});
    std::jthread t([&] {
        std::this_thread::sleep_for(200ms);
        terminal.send("\x03"); // ^C
        while (!window.has_quit())
            window.sleep_for(10ms);
    });
    window.run();
    cy::check(window.has_quit());
}

void test_closed_input()
{
    watchdog w;
    int old = dup(STDIN_FILENO);
    int null = open("/dev/null", O_RDONLY);
    dup2(null, STDIN_FILENO);
    ancy::run([](const ancy::event &) { return ancy::event_return{}; });
    dup2(old, STDIN_FILENO);
    close(old);
    close(null);
}

void test_independent_timers()
{
    watchdog w;
    fake_terminal terminal;
    ancy::window window({10, 2});
    int fast = 0, slow = 0, never = 0;
    ancy::timer t1(window, [&] { ++fast; });
    ancy::timer t2(window, [&] {
        if (++slow == 2)
            window.quit();
    });
    ancy::timer t3(window, [&] { ++never; });
    ancy::timer t4(window, [&] { ++never; });
    t1.set_timer(20ms);
    t2.set_timer(150ms);
    t3.set_timer(10ms);
    t3.set_timer(0ms); // Stopped
    window.run();
    cy::check_equal(slow, 2);
    cy::check(fast > slow);
    cy::check_equal(never, 0);
}

void test_window_timer()
{
    // The timer of the window is sent to widgets that don't have their own
    struct counter : ancy::widget
    {
        explicit counter(ancy::window &w) : widget(&w), m_window(w)
        {
        }
        void on_timer() override
        {
            if (++count == 3)
                m_window.quit();
        }
        ancy::window &m_window;
        int count = 0;
    };

    watchdog w;
    fake_terminal terminal;
    ancy::window window({10, 2});
    counter c(window);
    int other = 0;
    ancy::timer t(window, [&] { ++other; });
    t.set_timer(10s);
    window.set_timer(20ms);
    window.run();
    cy::check_equal(c.count, 3);
    cy::check_equal(other, 0);
}

void test_escape_twice()
{
    // At the speed of a person, so they aren't read together
    watchdog w;
    fake_terminal terminal;
    std::jthread sender([&] {
        std::this_thread::sleep_for(200ms);
        for (auto str : {"\x1b", "a", "\x1b", "\x1b"})
        {
            terminal.send(str);
            std::this_thread::sleep_for(150ms);
        }
    });
    std::vector<int> keys;
    ancy::run([&](const ancy::event &e) {
        if (e.is_key_press())
            keys.push_back(e.key);
        return ancy::event_return{};
    });
    cy::check(keys == std::vector<int>{ancy::ESC, 'a', ancy::ESC, ancy::ESC});
}

int main(int argc, const char *argv[])
{
    return cy::test(argc, argv,
                    {test_input, test_timer_is_not_delayed, test_resize, test_post, test_quit_from_thread,
                     test_interrupt_stops_threads, test_closed_input, test_independent_timers, test_window_timer,
                     test_escape_twice});
}
