#include "terminal.hpp"

#include <cutty/ansi/events.hpp>
#include <cutty/ansi/raw.hpp>

#include <algorithm>
#include <charconv>
#include <iostream>

namespace ancy = cutty::ansi;

using namespace std::chrono_literals;

namespace
{
constexpr char escape_char = 27;
constexpr int ctrl_c = 3;

// How long to wait to find out if ESC is a key press or the start of a sequence
constexpr auto escape_timeout = 50ms;

// Pressing ESC twice within this time exits
constexpr auto double_escape_time = 1s;

// Enables mouse tracking
class event_mode
{
  public:
    explicit event_mode(std::ostream &os) : m_os(os)
    {
        m_os << "\x1b[?1003h"
             << "\x1b[?1006h" << std::flush;
    }

    ~event_mode()
    {
        m_os << "\x1b[?1003l"
             << "\x1b[?1006l" << std::flush;

        // The terminal could still be sending mouse events, which would otherwise be displayed
        // after we exit. It has finished once it replies to something else.
        try
        {
            ancy::read_position(m_os, std::cin);
        }
        catch (...)
        {
        }
    }

  private:
    ancy::detail::raw_mode m_raw_mode;
    std::ostream &m_os;
};

std::vector<int> parse_numbers(std::string_view str)
{
    std::vector<int> result;
    while (true)
    {
        auto end = std::min(str.find(';'), str.size());
        int value = 0;
        std::from_chars(str.data(), str.data() + end, value);
        result.push_back(value);
        if (end == str.size())
            return result;
        str.remove_prefix(end + 1);
    }
}

int letter_key(char c)
{
    switch (c)
    {
    case 'A':
        return ancy::UP;
    case 'B':
        return ancy::DOWN;
    case 'C':
        return ancy::RIGHT;
    case 'D':
        return ancy::LEFT;
    case 'F':
        return ancy::END;
    case 'H':
        return ancy::HOME;
    case 'P':
        return ancy::F1;
    case 'Q':
        return ancy::F2;
    case 'S':
        return ancy::F4;
    case 'Z':
        return ancy::BACK_TAB;
    default:
        return 0;
    }
}

int numbered_key(int n)
{
    switch (n)
    {
    case 1:
    case 7:
        return ancy::HOME;
    case 2:
        return ancy::INSERT;
    case 3:
        return ancy::DEL;
    case 4:
    case 8:
        return ancy::END;
    case 5:
        return ancy::PAGE_UP;
    case 6:
        return ancy::PAGE_DOWN;
    // There are gaps in the numbers
    case 11:
    case 12:
    case 13:
    case 14:
    case 15:
        return ancy::F1 + n - 11;
    case 17:
    case 18:
    case 19:
    case 20:
    case 21:
        return ancy::F6 + n - 17;
    case 23:
    case 24:
        return ancy::F11 + n - 23;
    default:
        return 0;
    }
}

ancy::event make_key(int key, int modifiers = 0)
{
    return {.type = ancy::event_type::key_press,
            .key = key,
            .shift = (modifiers & 1) != 0,
            .ctrl = (modifiers & 4) != 0,
            .option = (modifiers & 2) != 0};
}

ancy::mouse_flags make_flags(const ancy::event &e, ancy::event_type type)
{
    using enum ancy::event_type;
    if (e.type != type)
        return {};

    ancy::mouse_flags f{.valid = true,
                        .click = type == mouse_click,
                        .scroll = type == mouse_scroll,
                        .move = type == mouse_move,
                        .release = type == mouse_release,
                        .shift = e.shift,
                        .ctrl = e.ctrl,
                        .option = e.option};

    int button = e.key & 3;
    if (type == mouse_scroll)
    {
        f.wheel_y = button == 0 ? 1 : button == 1 ? -1 : 0;
        f.wheel_x = button == 3 ? 1 : button == 2 ? -1 : 0;
    }
    else if (button != 3)
    {
        f.button = button;
    }
    return f;
}
} // namespace

////////////////////////////////////////////////////////////////////////////////////////////////////
// input_parser

ancy::input_parser::input_parser(position origin) : m_origin(origin)
{
}

std::vector<ancy::event> ancy::input_parser::parse(std::string_view bytes)
{
    std::vector<event> result;
    for (unsigned char c : bytes)
        parse(c, result);
    return result;
}

bool ancy::input_parser::pending() const
{
    return m_state != state::start;
}

std::vector<ancy::event> ancy::input_parser::flush()
{
    std::vector<event> result;
    if (m_state == state::escape)
        result.push_back(make_key(ESC));
    m_state = state::start;
    return result;
}

void ancy::input_parser::parse(unsigned char c, std::vector<event> &out)
{
    // A sequence that is interrupted by another one is discarded
    if (c == escape_char && m_state != state::escape)
    {
        m_state = state::escape;
        return;
    }

    switch (m_state)
    {
    case state::utf8:
        if ((c & 0xc0) == 0x80)
        {
            m_codepoint = (m_codepoint << 6) | (c & 0x3f);
            if (--m_remaining == 0)
            {
                m_state = state::start;
                if (m_codepoint <= 0x10ffff)
                    out.push_back(make_key(static_cast<int>(m_codepoint)));
            }
            return;
        }
        m_state = state::start;
        [[fallthrough]];

    case state::start:
        if (c < 0x80)
        {
            if (c)
                out.push_back(make_key(c));
        }
        else if (c >= 0xc0 && c < 0xf8)
        {
            m_remaining = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : 1;
            m_codepoint = c & (0x3f >> m_remaining);
            m_state = state::utf8;
        }
        break;

    case state::escape:
        m_state = state::start;
        if (c == '[')
        {
            m_params.clear();
            m_state = state::csi;
        }
        else if (c == 'O')
        {
            m_state = state::ss3;
        }
        else if (c == escape_char)
        {
            out.push_back(make_key(ESC));
            out.push_back(make_key(ESC));
        }
        else if (c < 0x80)
        {
            // This is how terminals send the option key
            out.push_back(make_key(c, 2));
        }
        break;

    case state::csi:
        if (c >= 0x40 && c <= 0x7e)
        {
            m_state = state::start;
            finish_csi(static_cast<char>(c), out);
        }
        else if (m_params.size() < 64)
        {
            m_params += static_cast<char>(c);
        }
        else
        {
            m_state = state::start;
        }
        break;

    case state::ss3:
        m_state = state::start;
        // As a CSI sequence, R is the position of the cursor
        if (int key = c == 'R' ? F3 : letter_key(static_cast<char>(c)))
            out.push_back(make_key(key));
        break;
    }
}

void ancy::input_parser::finish_csi(char final, std::vector<event> &out)
{
    std::string_view str = m_params;

    if (str.starts_with('<'))
    {
        // SGR mouse event: button ; x ; y
        auto params = parse_numbers(str.substr(1));
        if (params.size() != 3 || (final != 'M' && final != 'm'))
            return;

        // Flags in the button:
        // +0,1,2 = left, middle, right button
        // +3     = no button
        // +4     = shift key
        // +8     = option key
        // +16    = ctrl key
        // +32    = movement
        // +64    = scroll up (0), down (1), left (2) or right (3)
        int button = params[0];
        event e{.key = button,
                .x = params[1] - m_origin.x,
                .y = params[2] - m_origin.y,
                .shift = (button & 4) != 0,
                .ctrl = (button & 16) != 0,
                .option = (button & 8) != 0};

        if (button & 128)
            return; // Extra buttons are not supported
        else if (button & 64)
        {
            if (final == 'm')
                return;
            e.type = event_type::mouse_scroll;
        }
        else if (button & 32)
            e.type = event_type::mouse_move;
        else
            e.type = final == 'M' ? event_type::mouse_click : event_type::mouse_release;
        out.push_back(e);
        return;
    }

    auto params = parse_numbers(str);
    int modifiers = params.size() > 1 && params[1] > 0 ? params[1] - 1 : 0;
    int key = final == '~' ? numbered_key(params[0]) : letter_key(final);
    if (key)
        out.push_back(make_key(key, modifiers));
}

////////////////////////////////////////////////////////////////////////////////////////////////////
// Event loop

void ancy::run(const std::function<event_return(event)> &fn, std::chrono::milliseconds timeout, std::stop_token stop,
               waker *wake, std::optional<position> cursor)
{
    if (stop.stop_requested())
        return;

    using clock = std::chrono::steady_clock;

    event_mode mode(std::cout);

    // We need to know where the cursor is so we can calculate mouse moves relative to our window.
    if (!cursor)
        cursor = read_position(std::cout, std::cin);

    input_parser parser(*cursor);

    auto timer_deadline = clock::now() + timeout;
    auto escape_deadline = clock::now();

    // The two key presses usually arrive separately
    std::optional<clock::time_point> last_escape;

    // Returns true to exit the loop
    auto send_event = [&](const event &e) {
        auto r = fn(e);
        if (r.timeout != timeout || e.type == event_type::timer)
        {
            timeout = r.timeout;
            timer_deadline = clock::now() + timeout;
        }
        return r.exit || stop.stop_requested();
    };

    auto send_input = [&](const std::vector<event> &events) {
        for (auto &e : events)
        {
            if (send_event(e))
                return true;

            if (!e.is_key_press())
                continue;
            if (e.key == ctrl_c)
                return true;
            if (e.key != ESC)
            {
                last_escape.reset();
                continue;
            }
            auto now = clock::now();
            if (last_escape && now - *last_escape < double_escape_time)
                return true;
            last_escape = now;
        }
        return false;
    };

    while (true)
    {
        std::optional<clock::time_point> deadline;
        if (timeout > 0ms)
            deadline = timer_deadline;
        if (parser.pending())
            deadline = deadline ? std::min(*deadline, escape_deadline) : escape_deadline;

        std::optional<std::chrono::milliseconds> wait;
        if (deadline)
            wait = std::max(0ms, std::chrono::ceil<std::chrono::milliseconds>(*deadline - clock::now()));

        auto input = detail::wait_for_input(wake, wait);

        if (stop.stop_requested())
            return;

        if (!input.bytes.empty())
        {
            if (send_input(parser.parse(input.bytes)))
                return;
            escape_deadline = clock::now() + escape_timeout;
        }
        else if (parser.pending() && clock::now() >= escape_deadline)
        {
            if (send_input(parser.flush()))
                return;
        }

        if (input.resized)
        {
            auto size = get_terminal_size();
            if (send_event({.type = event_type::resize, .x = size.w, .y = size.h}))
                return;
        }

        if (input.wakeup && send_event({.type = event_type::wakeup}))
            return;

        if (timeout > 0ms && clock::now() >= timer_deadline && send_event({.type = event_type::timer}))
            return;

        if (input.closed)
            return;
    }
}

ancy::position ancy::read_position(std::ostream &os, std::istream &)
{
    if (!detail::is_input_terminal())
        return {0, 0};

    // Response:
    // ESC [ row ; column R
    os << "\x1b[6n" << std::flush;

    std::string reply;
    auto deadline = std::chrono::steady_clock::now() + 500ms;
    while (true)
    {
        auto wait = std::chrono::ceil<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
        if (wait <= 0ms)
            return {0, 0};

        auto input = detail::wait_for_input(nullptr, wait);
        if (input.closed)
            return {0, 0};
        reply += input.bytes;

        // The reply could be surrounded by other input
        for (auto end = reply.find('R'); end != std::string::npos; end = reply.find('R', end + 1))
        {
            auto start = reply.rfind("\x1b[", end);
            if (start == std::string::npos)
                continue;
            auto params = std::string_view(reply).substr(start + 2, end - start - 2);
            if (params.find_first_not_of("0123456789;") != std::string_view::npos)
                continue;
            if (auto numbers = parse_numbers(params); numbers.size() == 2)
                return {numbers[1], numbers[0]};
        }
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
// Events

bool ancy::event::is_key_press() const
{
    return type == event_type::key_press;
}

bool ancy::event::is_mouse() const
{
    return is_mouse_move() || is_mouse_click() || is_mouse_release() || is_mouse_scroll();
}

bool ancy::event::is_mouse_move() const
{
    return type == event_type::mouse_move;
}

bool ancy::event::is_mouse_click() const
{
    return type == event_type::mouse_click;
}

bool ancy::event::is_mouse_release() const
{
    return type == event_type::mouse_release;
}

bool ancy::event::is_mouse_scroll() const
{
    return type == event_type::mouse_scroll;
}

bool ancy::event::is_resize() const
{
    return type == event_type::resize;
}

bool ancy::event::is_wakeup() const
{
    return type == event_type::wakeup;
}

bool ancy::event::is_timer() const
{
    return type == event_type::timer;
}

bool ancy::event::shift_key() const
{
    return shift;
}

bool ancy::event::ctrl_key() const
{
    return ctrl;
}

bool ancy::event::option_key() const
{
    return option;
}

ancy::key_press::key_press(const event &e) : m_key(e.is_key_press() ? e.key : 0)
{
}

ancy::key_press::operator bool() const
{
    return m_key;
}

int ancy::key_press::key() const
{
    return m_key;
}

ancy::mouse_event::mouse_event(mouse_flags f, position p) : m_flags(f), m_position(p)
{
}

ancy::mouse_event::operator bool() const
{
    return m_flags.valid;
}

ancy::position ancy::mouse_event::pos() const
{
    return m_position;
}

bool ancy::mouse_event::shift() const
{
    return m_flags.shift;
}

bool ancy::mouse_event::ctrl() const
{
    return m_flags.ctrl;
}

bool ancy::mouse_event::option() const
{
    return m_flags.option;
}

ancy::mouse_flags ancy::mouse_event::flags() const
{
    return m_flags;
}

ancy::mouse_click::mouse_click(const event &e) : mouse_event(make_flags(e, event_type::mouse_click), {e.x, e.y})
{
}

ancy::mouse_release::mouse_release(const event &e) : mouse_event(make_flags(e, event_type::mouse_release), {e.x, e.y})
{
}

ancy::mouse_move::mouse_move(const event &e) : mouse_event(make_flags(e, event_type::mouse_move), {e.x, e.y})
{
}

ancy::mouse_scroll::mouse_scroll(const event &e) : mouse_event(make_flags(e, event_type::mouse_scroll), {e.x, e.y})
{
}
