#pragma once

#include "events.hpp"
#include "theme.hpp"
#include "writer.hpp"

namespace cutty::ansi
{

// Something that is displayed in a window, or responds to its events.
//
// The parent must be a `window`, and must outlive the widget. All positions are relative to the
// window.
class widget
{
  public:
    widget();
    widget(const widget &) = delete;
    widget &operator=(const widget &) = delete;

    // This is a pointer because widget(widget&) would be a copy constructor
    explicit widget(widget *parent);
    widget(widget &parent, position p, size s);
    virtual ~widget();

    virtual void draw(writer &w);

    // Moves or resizes the widget, and draws it. This doesn't erase it from its old position.
    void set_bounds(const rectangle &r);
    rectangle bounds() const;
    bool mouse_hit(position) const;

    // Events
    virtual void key_press(char32_t k);
    virtual void mouse_click(position p, mouse_flags);
    virtual void mouse_release(position p, mouse_flags);
    virtual void mouse_move(position p, mouse_flags);
    virtual void mouse_scroll(position p, mouse_flags);
    virtual void on_timer();

    // The terminal has changed size. By default, this draws the widget again.
    virtual void on_resize(size window_size);

    // Calls on_timer() at regular intervals, or stops if the interval is 0
    virtual void set_timer(std::chrono::milliseconds interval);

    // Focus
    virtual bool can_take_focus();
    virtual void grant_focus(bool has_focus);

    // When this widget has the focus, whether it needs this key. If so, the key isn't sent to other
    // widgets or used to change the focus.
    virtual bool uses_key(char32_t k) const;

    // These are implemented by the window
    virtual void add_child(widget &child);
    virtual void remove_child(widget &child);
    virtual void set_child_timer(widget &child, std::chrono::milliseconds interval);
    virtual void set_focus(widget &child);
    virtual void next_focus();
    virtual void prev_focus();
    virtual writer &get_writer();

  protected:
    widget *m_parent = nullptr;
    position m_position;
    size m_size;

    void redraw();
};

} // namespace cutty::ansi
