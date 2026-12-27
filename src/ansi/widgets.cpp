#include <cutty/ansi/widgets.hpp>

#include <stdexcept>
#include <utility>

namespace ancy = cutty::ansi;

////////////////////////////////////////////////////////////////////////////////////////////////////
// Themes

const ancy::theme &ancy::default_theme()
{
    static const theme t;
    return t;
}

const ancy::theme &ancy::ascii_theme()
{
    static const theme t{.window{},
                         .title{.weight = weight::heavy},
                         .text{},
                         .data_text{},
                         .text_input{.underline = underline::single_line},
                         .disabled_text{.weight = weight::light, .underline = underline::single_line},
                         .button_normal{.weight = weight::heavy},
                         .button_focus{.weight = weight::heavy, .reverse = true},
                         .x_normal{.weight = weight::heavy},
                         .x_highlight{.weight = weight::heavy, .reverse = true},
                         .status{.reverse = true},
                         .progress{}};
    return t;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
// widget

ancy::widget::widget() = default;

ancy::widget::widget(widget *parent) : m_parent{parent}
{
    m_parent->add_child(*this);
}

ancy::widget::widget(widget &parent, position p, size s) : m_parent(&parent), m_position(p), m_size(s)
{
    m_parent->add_child(*this);
}

ancy::widget::~widget()
{
    if (m_parent)
    {
        m_parent->remove_child(*this);
    }
}

void ancy::widget::draw(writer &)
{
}

void ancy::widget::redraw()
{
    draw(get_writer());
}

void ancy::widget::set_bounds(const rectangle &r)
{
    m_position = r.position;
    m_size = r.size;
    redraw();
}

ancy::rectangle ancy::widget::bounds() const
{
    return {m_position, m_size};
}

bool ancy::widget::mouse_hit(position p) const
{
    return bounds().contains(p);
}

void ancy::widget::key_press(char32_t)
{
}

void ancy::widget::mouse_click(position, mouse_flags)
{
}

void ancy::widget::mouse_release(position, mouse_flags)
{
}

void ancy::widget::mouse_move(position p, mouse_flags)
{
    if (m_parent && mouse_hit(p) && can_take_focus())
    {
        m_parent->set_focus(*this);
    }
}

void ancy::widget::mouse_scroll(position, mouse_flags)
{
}

void ancy::widget::on_timer()
{
}

void ancy::widget::on_resize(size)
{
    redraw();
}

void ancy::widget::set_timer(std::chrono::milliseconds interval)
{
    set_child_timer(*this, interval);
}

bool ancy::widget::can_take_focus()
{
    return false;
}

void ancy::widget::grant_focus(bool)
{
}

bool ancy::widget::uses_key(char32_t) const
{
    return false;
}

void ancy::widget::add_child(widget &)
{
}

void ancy::widget::remove_child(widget &)
{
}

void ancy::widget::set_child_timer(widget &child, std::chrono::milliseconds interval)
{
    if (m_parent)
    {
        m_parent->set_child_timer(child, interval);
    }
}

void ancy::widget::set_focus(widget &)
{
}

void ancy::widget::next_focus()
{
}

void ancy::widget::prev_focus()
{
}

ancy::writer &ancy::widget::get_writer()
{
    if (!m_parent)
    {
        throw std::runtime_error("No writer!");
    }
    return m_parent->get_writer();
}

////////////////////////////////////////////////////////////////////////////////////////////////////
// progress_bar

ancy::progress_bar::progress_bar(const progress_bar_options &options)
    : widget(options.parent, options.position, options.size), m_style(options.style), m_value(options.value),
      m_max_value(options.max_value)
{
    redraw();
}

void ancy::progress_bar::set_progress(int value, int max)
{
    m_value = value;
    m_max_value = max;
    redraw();
}

void ancy::progress_bar::draw(writer &w)
{
    for (int y = 0; y < m_size.h; ++y)
    {
        draw_progress(w, m_style, {m_position.x, m_position.y + y}, m_size.w, m_value, m_max_value);
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
// Commands

ancy::key_command::key_command(widget &parent, char32_t key, std::function<void()> fn)
    : widget(&parent), m_key(key), m_function(std::move(fn))
{
}

void ancy::key_command::key_press(char32_t key)
{
    if (key == m_key)
    {
        m_function();
    }
}

ancy::move_command::move_command(widget &parent, std::function<void(position, mouse_flags)> fn)
    : widget(&parent), m_function(std::move(fn))
{
}

void ancy::move_command::mouse_move(position p, mouse_flags f)
{
    m_function(p, f);
}

ancy::click_command::click_command(widget &parent, std::function<void(position, mouse_flags)> fn)
    : widget(&parent), m_function(std::move(fn))
{
}

void ancy::click_command::mouse_click(position p, mouse_flags f)
{
    m_function(p, f);
}

ancy::scroll_command::scroll_command(widget &parent, std::function<void(position, mouse_flags)> fn)
    : widget(&parent), m_function(std::move(fn))
{
}

void ancy::scroll_command::mouse_scroll(position p, mouse_flags f)
{
    m_function(p, f);
}

ancy::resize_command::resize_command(widget &parent, std::function<void(size)> fn)
    : widget(&parent), m_function(std::move(fn))
{
}

void ancy::resize_command::on_resize(size s)
{
    m_function(s);
}

ancy::timer::timer(widget &parent, std::function<void()> fn) : widget(&parent), m_command(std::move(fn))
{
}

void ancy::timer::on_timer()
{
    m_command();
}
