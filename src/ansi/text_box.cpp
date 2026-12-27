#include <cutty/ansi/unicode.hpp>
#include <cutty/ansi/widgets.hpp>

#include <algorithm>

namespace ancy = cutty::ansi;

ancy::text_box::text_box(widget &parent, position p, size s, const style &st, const theme &t, std::string_view text)
    : widget(parent, p, s), m_style(st), m_button_normal(t.button_normal), m_button_focus(t.button_focus)
{
    set_text(text);
}

void ancy::text_box::set_text(std::string_view s)
{
    m_text = to_utf32(s);
    m_hidden = 0;
    redraw();
}

bool ancy::text_box::has_left_anchor() const
{
    return m_hidden > 0;
}

bool ancy::text_box::has_right_anchor() const
{
    return static_cast<int>(m_text.size()) > m_size.w + m_hidden;
}

void ancy::text_box::draw(writer &w)
{
    const auto &anchor_style = m_has_focus ? m_button_focus : m_button_normal;
    for (int i = 0; i < m_size.w; ++i)
    {
        const int j = i + m_hidden;
        character ch{.style = m_style};
        if (i == 0 && has_left_anchor())
        {
            ch = {anchor_style, '<'};
        }
        else if (i == m_size.w - 1 && has_right_anchor())
        {
            ch = {anchor_style, '>'};
        }
        else if (j < static_cast<int>(m_text.size()))
        {
            ch.ch = m_text[j];
        }
        w.put(ch, {m_position.x + i, m_position.y});
    }

    if (m_has_focus)
    {
        w.show_cursor({m_position.x + m_size.w - 1, m_position.y});
    }
}

void ancy::text_box::scroll_left()
{
    m_hidden = std::max(0, m_hidden - std::max(1, m_size.w - 2));
    redraw();
}

void ancy::text_box::scroll_right()
{
    if (has_right_anchor())
    {
        // The anchors cover two characters
        m_hidden += std::max(1, m_size.w - 2);
        redraw();
    }
}

bool ancy::text_box::uses_key(char32_t key) const
{
    return m_has_focus && (key == LEFT || key == RIGHT || key == '<' || key == '>');
}

void ancy::text_box::key_press(char32_t key)
{
    if (!uses_key(key))
    {
        return;
    }
    if (key == LEFT || key == '<')
    {
        scroll_left();
    }
    else
    {
        scroll_right();
    }
}

void ancy::text_box::mouse_click(position p, mouse_flags)
{
    const position right{m_position.x + m_size.w - 1, m_position.y};
    if (p == right && has_right_anchor())
    {
        scroll_right();
    }
    else if (p == m_position && has_left_anchor())
    {
        scroll_left();
    }
}

bool ancy::text_box::can_take_focus()
{
    return has_left_anchor() || has_right_anchor();
}

void ancy::text_box::grant_focus(bool b)
{
    if (b != m_has_focus)
    {
        m_has_focus = b;
        redraw();
    }
}
