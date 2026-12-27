#include <cutty/ansi/unicode.hpp>
#include <cutty/ansi/widgets.hpp>

#include <algorithm>
#include <utility>

namespace ancy = cutty::ansi;

namespace
{
constexpr char32_t ctrl_h = 8; // Some terminals send this for backspace

bool is_text(char32_t key)
{
    return key >= ' ' && key < 0x110000 && !(key >= 0x7f && key < 0xa0);
}
} // namespace

ancy::text_input::text_input(widget &parent, position p, size s, const theme &t, std::string_view text,
                             std::string_view prompt, std::function<void()> change_action,
                             std::function<void()> enter_action)
    : widget(parent, p, s), on_changed(std::move(change_action)), on_enter(std::move(enter_action)),
      m_text_style(t.text_input), m_prompt_style(t.disabled_text), m_prompt(to_utf32(prompt))
{
    set_text(text);
}

void ancy::text_input::set_text(std::string_view text)
{
    m_chars = to_utf32(text);
    m_text = to_utf8(m_chars);
    m_cursor = static_cast<int>(m_chars.size());
    scroll_to_cursor();
    redraw();
}

const std::string &ancy::text_input::get_text() const
{
    return m_text;
}

void ancy::text_input::scroll_to_cursor()
{
    const int length = static_cast<int>(m_chars.size());

    // Don't leave empty space after deleting. There is space for the cursor after the last character.
    m_hidden = std::clamp(m_hidden, 0, std::max(0, length - m_size.w + 1));

    // Markers are displayed at either end if there is more text, so keep the cursor away from them
    if (m_cursor <= m_hidden)
    {
        m_hidden = std::max(0, m_cursor - 1);
    }
    const int last = m_hidden + m_size.w - 1;
    if (m_cursor > last || (m_cursor == last && length > last + 1))
    {
        m_hidden = m_cursor - m_size.w + (m_cursor == length ? 1 : 2);
    }
}

void ancy::text_input::draw(writer &w)
{
    const bool empty = m_chars.empty();
    const auto &str = empty ? m_prompt : m_chars;
    const int length = static_cast<int>(str.size());

    for (int i = 0; i < m_size.w; ++i)
    {
        const int j = i + m_hidden;
        character ch{.style = empty ? m_prompt_style : m_text_style};
        if (i == 0 && m_hidden > 0)
        {
            ch.ch = '<';
        }
        else if (i == m_size.w - 1 && j + 1 < length)
        {
            ch.ch = '>';
        }
        else if (j < length)
        {
            ch.ch = str[j];
        }
        w.put(ch, {m_position.x + i, m_position.y});
    }

    if (m_has_focus)
    {
        w.show_cursor({m_position.x + m_cursor - m_hidden, m_position.y});
    }
}

bool ancy::text_input::uses_key(char32_t key) const
{
    if (!m_has_focus)
    {
        return false;
    }
    switch (key)
    {
    case ENTER:
    case BACKSPACE:
    case ctrl_h:
    case DEL:
    case LEFT:
    case RIGHT:
    case HOME:
    case END:
        return true;
    default:
        return is_text(key);
    }
}

void ancy::text_input::key_press(char32_t key)
{
    if (!uses_key(key))
    {
        return;
    }

    const int length = static_cast<int>(m_chars.size());
    bool changed = false;
    switch (key)
    {
    case ENTER:
        if (on_enter)
            on_enter();
        return;
    case BACKSPACE:
    case ctrl_h:
        if (m_cursor > 0)
        {
            m_chars.erase(--m_cursor, 1);
            changed = true;
        }
        break;
    case DEL:
        if (m_cursor < length)
        {
            m_chars.erase(m_cursor, 1);
            changed = true;
        }
        break;
    case LEFT:
        m_cursor = std::max(0, m_cursor - 1);
        break;
    case RIGHT:
        m_cursor = std::min(length, m_cursor + 1);
        break;
    case HOME:
        m_cursor = 0;
        break;
    case END:
        m_cursor = length;
        break;
    default:
        m_chars.insert(m_cursor++, 1, key);
        changed = true;
        break;
    }

    if (changed)
    {
        m_text = to_utf8(m_chars);
    }
    scroll_to_cursor();
    redraw();

    // Do this last, because it could change the text again
    if (changed && on_changed)
    {
        on_changed();
    }
}

void ancy::text_input::mouse_click(position p, mouse_flags)
{
    if (!mouse_hit(p))
    {
        return;
    }
    m_parent->set_focus(*this);
    m_cursor = std::min(m_hidden + p.x - m_position.x, static_cast<int>(m_chars.size()));
    scroll_to_cursor();
    redraw();
}

bool ancy::text_input::can_take_focus()
{
    return true;
}

void ancy::text_input::grant_focus(bool b)
{
    if (b != m_has_focus)
    {
        m_has_focus = b;
        redraw();
    }
}
