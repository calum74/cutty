#include <cutty/ansi/unicode.hpp>
#include <cutty/ansi/widgets.hpp>

#include <algorithm>
#include <utility>

namespace ancy = cutty::ansi;

namespace
{
char32_t to_lower(char32_t c)
{
    return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
}
} // namespace

ancy::button::button(widget &parent, position p, size s, char32_t hotkey, std::string_view text, const style &normal,
                     const style &focus, std::function<void()> action)
    : widget(parent, p, s), m_key(to_lower(hotkey)), m_normal(normal), m_focus(focus), m_action(std::move(action))
{
    set_text(text);
}

void ancy::button::set_text(std::string_view text)
{
    m_text = to_utf32(text);
    redraw();
}

void ancy::button::draw(writer &w)
{
    const int length = static_cast<int>(m_text.size());
    const int left = std::max(0, (m_size.w - length) / 2);
    const int middle = (m_size.h - 1) / 2;

    // Underline the first letter that matches the hotkey
    int hotkey = -1;
    for (int i = 0; m_key && i < length && hotkey < 0; ++i)
    {
        if (to_lower(m_text[i]) == m_key)
            hotkey = i;
    }

    const auto &style = m_has_focus ? m_focus : m_normal;
    for (int y = 0; y < m_size.h; ++y)
    {
        for (int x = 0; x < m_size.w; ++x)
        {
            character c{.style = style};
            const int i = x - left;
            if (y == middle && i >= 0 && i < length)
            {
                c.ch = m_text[i];
                if (i == hotkey)
                    c.style.underline = underline::single_line;
            }
            w.put(c, {m_position.x + x, m_position.y + y});
        }
    }

    if (m_has_focus)
    {
        w.show_cursor({m_position.x, m_position.y + middle});
    }
}

void ancy::button::key_press(char32_t k)
{
    if ((m_key && to_lower(k) == m_key) || uses_key(k))
    {
        if (m_action)
            m_action();
    }
}

bool ancy::button::uses_key(char32_t k) const
{
    return m_has_focus && (k == ENTER || k == ' ');
}

void ancy::button::mouse_click(position p, mouse_flags f)
{
    if (f.button == 0 && mouse_hit(p) && m_action)
    {
        m_action();
    }
}

bool ancy::button::can_take_focus()
{
    return true;
}

void ancy::button::grant_focus(bool f)
{
    if (f != m_has_focus)
    {
        m_has_focus = f;
        redraw();
    }
}
