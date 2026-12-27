#include <cutty/ansi/events.hpp>
#include <cutty/ansi/raw.hpp>
#include <cutty/ansi/unicode.hpp>
#include <cutty/ansi/window.hpp>

#include <algorithm>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <stop_token>
#include <utility>
#include <vector>

namespace ancy = cutty::ansi;

class ancy::window::impl
{
  public:
    using clock = std::chrono::steady_clock;

    // `s` is the size of the window, or nothing for full screen
    impl(std::optional<size> s, std::ostream &os);

    struct viewport_character : character
    {
        bool dirty = false;
    };

    struct child_timer
    {
        widget *child; // nullptr for the timer of the window
        std::chrono::milliseconds interval;
        clock::time_point deadline;
    };

    void run_posted();
    void set_timer(widget *child, std::chrono::milliseconds interval);
    std::chrono::milliseconds next_timeout() const;
    child_timer *find_timer(const widget *child);
    void reset_cursor();
    bool can_focus() const;

    // Calls a function for each child. The function can add and remove children.
    void for_each(std::vector<widget *> children, auto &&fn)
    {
        // remove_child() clears the pointers. It isn't enough to look for the child in m_children,
        // because a new widget can have the same address as one that was destroyed.
        struct iteration
        {
            iteration(impl &i, std::vector<widget *> &children) : m_impl(i)
            {
                m_impl.m_iterations.push_back(&children);
            }
            ~iteration()
            {
                m_impl.m_iterations.pop_back();
            }
            impl &m_impl;
        } guard(*this, children);

        for (std::size_t i = 0; i < children.size(); ++i)
        {
            if (children[i])
                fn(*children[i]);
        }
    }

    void for_each_child(auto &&fn)
    {
        for_each(m_children, fn);
    }

    std::ostream &m_os;
    raw_writer m_underlying;
    const bool m_alt_screen;

    position m_position; // Where the next character is written
    style m_style;
    size m_dimensions;
    std::vector<viewport_character> m_data;
    std::vector<int> m_dirty_list;

    // Changes to the cursor are displayed by flush()
    bool m_show_cursor;
    bool m_cursor_visible; // The state of the terminal
    position m_cursor_position;

    std::vector<widget *> m_children;
    std::vector<std::vector<widget *> *> m_iterations; // The calls to for_each() in progress
    std::vector<child_timer> m_timers;
    widget *m_focus = nullptr;

    std::mutex m_mutex; // Protects m_posted
    std::condition_variable_any m_stop_cond;
    std::stop_source m_quit;
    waker m_waker;
    std::vector<std::function<void()>> m_posted;
};

ancy::window::impl::impl(std::optional<size> s, std::ostream &os)
    : m_os(os), m_underlying(os), m_alt_screen(!s), m_dimensions(s ? *s : get_terminal_size()),
      m_data(static_cast<std::size_t>(m_dimensions.w) * m_dimensions.h), m_cursor_visible(true)
{
    reset_cursor();
    if (m_alt_screen)
    {
        alternate_screen_on(m_os);
        wrap_off(m_os);

        // The cursor doesn't move when switching screens
        m_underlying.clear_screen();
        m_underlying.hide_cursor();
        m_cursor_visible = false;
    }
    else
    {
        // Make space for the window
        for (int i = 0; i < m_dimensions.h; i++)
        {
            m_underlying.endl();
        }
    }
}

// By default, there is no cursor in a full screen window. Otherwise, the cursor is below the window.
void ancy::window::impl::reset_cursor()
{
    m_show_cursor = !m_alt_screen;
    m_cursor_position = m_alt_screen ? position{0, 0} : position{0, m_dimensions.h};
}

ancy::window::window() : m_impl(std::make_unique<impl>(std::nullopt, std::cout))
{
}

ancy::window::window(size s, std::ostream &os) : m_impl(std::make_unique<impl>(s, os))
{
}

ancy::window::~window()
{
    if (!m_impl->m_cursor_visible)
    {
        m_impl->m_underlying.show_cursor();
    }

    if (m_impl->m_alt_screen)
    {
        wrap_on(m_impl->m_os);
        alternate_screen_off(m_impl->m_os);
    }
    else
    {
        m_impl->m_underlying.go_to({0, m_impl->m_dimensions.h});
    }
    m_impl->m_underlying.flush();
}

void ancy::window::flush()
{
    auto &w = m_impl->m_underlying;
    if (!m_impl->m_dirty_list.empty())
    {
        // Otherwise the cursor flickers around the screen
        if (m_impl->m_cursor_visible)
        {
            w.hide_cursor();
            m_impl->m_cursor_visible = false;
        }

        std::sort(m_impl->m_dirty_list.begin(), m_impl->m_dirty_list.end());
        for (auto index : m_impl->m_dirty_list)
        {
            auto &c = m_impl->m_data[index];
            w.put(c, {index % m_impl->m_dimensions.w, index / m_impl->m_dimensions.w});
            c.dirty = false;
        }
        m_impl->m_dirty_list.clear();
        w.reset();
    }

    if (m_impl->m_show_cursor)
    {
        w.go_to(m_impl->m_cursor_position);
    }
    else if (!m_impl->m_alt_screen)
    {
        w.go_to({0, m_impl->m_dimensions.h});
    }

    if (m_impl->m_show_cursor != m_impl->m_cursor_visible)
    {
        if (m_impl->m_show_cursor)
            w.show_cursor();
        else
            w.hide_cursor();
        m_impl->m_cursor_visible = m_impl->m_show_cursor;
    }
    w.flush();
}

void ancy::window::put(const character &ch, position p)
{
    if (p.x < 0 || p.x >= m_impl->m_dimensions.w || p.y < 0 || p.y >= m_impl->m_dimensions.h)
    {
        return;
    }

    auto index = p.x + p.y * m_impl->m_dimensions.w;
    auto &my_char = m_impl->m_data[index];
    if (ch.ch != my_char.ch || ch.style != my_char.style)
    {
        my_char.style = ch.style;
        my_char.ch = ch.ch;
        if (!my_char.dirty)
        {
            m_impl->m_dirty_list.push_back(index);
            my_char.dirty = true;
        }
    }
}

ancy::size ancy::window::dimensions() const
{
    return m_impl->m_dimensions;
}

void ancy::window::put(const character &c)
{
    put(c, m_impl->m_position);
    ++m_impl->m_position.x;
}

void ancy::window::endl()
{
    m_impl->m_position.y++;
    m_impl->m_position.x = 0;
}

void ancy::window::text(std::string_view sv)
{
    text(m_impl->m_style, sv);
}

void ancy::window::text(const style &s, std::string_view sv)
{
    character ch{.style = s};
    while (!sv.empty())
    {
        ch.ch = read_utf8(sv);
        if (ch.ch == '\n')
        {
            endl();
        }
        else
        {
            put(ch);
        }
    }
}

void ancy::window::apply(const style &s)
{
    m_impl->m_style = s;
}

void ancy::window::go_to(position p)
{
    m_impl->m_position = p;
}

void ancy::window::reset()
{
    m_impl->m_style = {};
}

ancy::writer &ancy::window::get_writer()
{
    return *this;
}

void ancy::window::add_child(widget &w)
{
    // This is called by the constructor of `widget`, so we can't call its virtual functions yet.
    // run() chooses the initial focus.
    m_impl->m_children.push_back(&w);
}

void ancy::window::remove_child(widget &w)
{
    if (m_impl->m_focus == &w)
    {
        m_impl->m_focus = nullptr;
        m_impl->reset_cursor();
    }
    std::erase(m_impl->m_children, &w);
    for (auto *children : m_impl->m_iterations)
    {
        std::ranges::replace(*children, &w, static_cast<widget *>(nullptr));
    }
    std::erase_if(m_impl->m_timers, [&](const auto &t) { return t.child == &w; });
}

void ancy::window::draw(writer &w)
{
    m_impl->for_each_child([&](widget &child) { child.draw(w); });
}

void ancy::window::run()
{
    if (!m_impl->m_focus)
    {
        next_focus();
    }

    flush();
    auto mouse_offset = m_impl->m_underlying.current_position();
    auto handle_event = [this, mouse_offset](const event &e) {
        if (ansi::key_press p{e})
        {
            key_press(p.key());
        }
        else if (ansi::mouse_click c{e})
        {
            mouse_click(c.pos() + mouse_offset, c.flags());
        }
        else if (ansi::mouse_release r{e})
        {
            mouse_release(r.pos() + mouse_offset, r.flags());
        }
        else if (ansi::mouse_move m{e})
        {
            mouse_move(m.pos() + mouse_offset, m.flags());
        }
        else if (ansi::mouse_scroll s{e})
        {
            mouse_scroll(s.pos() + mouse_offset, s.flags());
        }
        else if (e.is_timer())
        {
            run_timers();
        }
        else if (e.is_resize())
        {
            on_resize({e.x, e.y});
        }
        else if (e.is_wakeup())
        {
            m_impl->run_posted();
        }
        flush();
        return event_return{has_quit(), m_impl->next_timeout()};
    };

    // A full screen window knows where the cursor is
    auto cursor = m_impl->m_alt_screen ? std::optional(mouse_offset + position{1, 1}) : std::nullopt;
    ansi::run(handle_event, m_impl->next_timeout(), m_impl->m_quit.get_token(), &m_impl->m_waker, cursor);

    // The user can also exit using ^C, so tell any other threads to finish
    m_impl->m_quit.request_stop();
}

void ancy::window::key_press(char32_t ch)
{
    if (m_impl->m_focus && m_impl->m_focus->uses_key(ch))
    {
        m_impl->m_focus->key_press(ch);
    }
    else if ((ch == UP || ch == BACK_TAB) && m_impl->can_focus())
    {
        prev_focus();
    }
    else if ((ch == DOWN || ch == TAB) && m_impl->can_focus())
    {
        next_focus();
    }
    else
    {
        // Shortcuts work whichever widget has the focus
        m_impl->for_each_child([&](widget &child) { child.key_press(ch); });
    }
}

void ancy::window::mouse_click(position p, mouse_flags f)
{
    m_impl->for_each_child([&](widget &child) { child.mouse_click(p, f); });
}

void ancy::window::mouse_release(position p, mouse_flags f)
{
    m_impl->for_each_child([&](widget &child) { child.mouse_release(p, f); });
}

void ancy::window::mouse_move(position p, mouse_flags f)
{
    m_impl->for_each_child([&](widget &child) { child.mouse_move(p, f); });
}

void ancy::window::mouse_scroll(position p, mouse_flags f)
{
    m_impl->for_each_child([&](widget &child) { child.mouse_scroll(p, f); });
}

void ancy::window::quit()
{
    m_impl->m_quit.request_stop();
    m_impl->m_waker.notify();
}

std::function<void()> ancy::window::quit_action()
{
    return [this] { quit(); };
}

ancy::position ancy::window::current_position() const
{
    return m_impl->m_position;
}

void ancy::window::show_cursor()
{
    m_impl->m_show_cursor = true;
}

void ancy::window::show_cursor(position p)
{
    m_impl->m_show_cursor = true;
    m_impl->m_cursor_position = p;
}

void ancy::window::hide_cursor()
{
    m_impl->m_show_cursor = false;
}

bool ancy::window::impl::can_focus() const
{
    return std::ranges::any_of(m_children, [](widget *w) { return w->can_take_focus(); });
}

void ancy::window::set_focus(widget &child)
{
    if (m_impl->m_focus == &child)
    {
        return;
    }
    if (m_impl->m_focus)
    {
        m_impl->m_focus->grant_focus(false);
        m_impl->reset_cursor();
    }
    m_impl->m_focus = &child;
    child.grant_focus(true);
}

void ancy::window::next_focus()
{
    // Start after the current widget, and wrap around to it
    const auto &children = m_impl->m_children;
    const auto count = children.size();
    const auto start = std::ranges::find(children, m_impl->m_focus) - children.begin();
    for (std::size_t i = 1; i <= count + 1; ++i)
    {
        const auto index = (start + i) % (count + 1);
        if (index < count && children[index]->can_take_focus())
        {
            set_focus(*children[index]);
            return;
        }
    }
}

void ancy::window::prev_focus()
{
    const auto &children = m_impl->m_children;
    const auto count = children.size();
    const auto start = std::ranges::find(children, m_impl->m_focus) - children.begin();
    for (std::size_t i = 1; i <= count + 1; ++i)
    {
        const auto index = (start + count + 1 - i) % (count + 1);
        if (index < count && children[index]->can_take_focus())
        {
            set_focus(*children[index]);
            return;
        }
    }
}

void ancy::window::set_timer(std::chrono::milliseconds interval)
{
    m_impl->set_timer(nullptr, interval);
}

void ancy::window::set_child_timer(widget &child, std::chrono::milliseconds interval)
{
    m_impl->set_timer(&child, interval);
}

void ancy::window::on_timer()
{
    // Widgets with their own timers are called separately
    m_impl->for_each_child([&](widget &child) {
        if (!m_impl->find_timer(&child))
            child.on_timer();
    });
}

void ancy::window::run_timers()
{
    // Timers can be changed or removed by on_timer(), so find out which ones to call first
    const auto now = impl::clock::now();
    std::vector<widget *> ready;
    bool window_ready = false;
    for (auto &t : m_impl->m_timers)
    {
        if (t.interval.count() > 0 && t.deadline <= now)
        {
            t.deadline = now + t.interval;
            if (t.child)
                ready.push_back(t.child);
            else
                window_ready = true;
        }
    }

    m_impl->for_each(std::move(ready), [&](widget &child) {
        // It could have been stopped by a previous timer
        if (m_impl->find_timer(&child)->interval.count() > 0)
            child.on_timer();
    });
    if (window_ready)
    {
        on_timer();
    }
}

ancy::window::impl::child_timer *ancy::window::impl::find_timer(const widget *child)
{
    auto it = std::ranges::find(m_timers, child, &child_timer::child);
    return it == m_timers.end() ? nullptr : &*it;
}

void ancy::window::impl::set_timer(widget *child, std::chrono::milliseconds interval)
{
    // Keep stopped timers, to remember that the widget has its own
    const child_timer timer{child, interval, clock::now() + interval};
    if (auto *t = find_timer(child))
        *t = timer;
    else
        m_timers.push_back(timer);
}

// The time until the next timer, or 0 if there isn't one
std::chrono::milliseconds ancy::window::impl::next_timeout() const
{
    using std::chrono::milliseconds;
    milliseconds result{0};
    const auto now = clock::now();
    for (auto &t : m_timers)
    {
        if (t.interval.count() > 0)
        {
            auto remaining = std::max(milliseconds(1), std::chrono::ceil<milliseconds>(t.deadline - now));
            result = result.count() ? std::min(result, remaining) : remaining;
        }
    }
    return result;
}

bool ancy::window::has_quit() const
{
    return m_impl->m_quit.get_token().stop_requested();
}

void ancy::window::sleep_for(std::chrono::milliseconds ms)
{
    std::unique_lock lock(m_impl->m_mutex);
    m_impl->m_stop_cond.wait_for(lock, m_impl->m_quit.get_token(), ms, [] { return false; });
}

void ancy::window::post(std::function<void()> fn)
{
    {
        std::lock_guard lock(m_impl->m_mutex);
        m_impl->m_posted.push_back(std::move(fn));
    }
    m_impl->m_waker.notify();
}

void ancy::window::impl::run_posted()
{
    // Functions can call post(), so don't hold the lock
    std::vector<std::function<void()>> functions;
    {
        std::lock_guard lock(m_mutex);
        functions.swap(m_posted);
    }
    for (auto &fn : functions)
    {
        fn();
    }
}

void ancy::window::on_resize(size new_size)
{
    if (m_impl->m_alt_screen)
    {
        auto old_size = m_impl->m_dimensions;
        auto old_data = std::move(m_impl->m_data);

        m_impl->m_dimensions = new_size;
        m_impl->m_data.assign(static_cast<std::size_t>(new_size.w) * new_size.h, {});
        m_impl->m_dirty_list.clear();

        // Terminals can move the existing text, so start again
        m_impl->m_underlying.clear_screen();
        for (int y = 0; y < std::min(old_size.h, new_size.h); ++y)
        {
            for (int x = 0; x < std::min(old_size.w, new_size.w); ++x)
            {
                put(old_data[x + y * old_size.w], position{x, y});
            }
        }
    }

    m_impl->for_each_child([&](widget &child) { child.on_resize(new_size); });
}
