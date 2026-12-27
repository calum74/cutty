#pragma once

#include "widget.hpp"

#include <functional>
#include <string>

namespace cutty::ansi
{
////////////////////////////////////////////////////////////////////////////////////////////////////
// Drawing functions, which work with any writer

enum class line_style
{
    none,    // Spaces, so only the background colour is visible
    ascii,   // + - |
    solid,   // █
    double_, // ╔ ╗ ╚ ╝ ═ ║
    light,   // ┌ ┐ └ ┘ ─ │
    heavy,   // ┏ ┓ ┗ ┛ ━ ┃
    rounded, // ╭ ╮ ╰ ╯ ─ │
    half     // ▛ ▜ ▙ ▟ ▀ ▄ ▌ ▐
};

// Draws the outline of a box, which must be at least 2x2
void draw_box(writer &w, const style &s, line_style, position p, size sz);

// Draws a horizontal bar, with a resolution of 1/8 of a character
void draw_progress(writer &w, const style &s, position p, int width, int value, int max);

inline void draw_progress(writer &w, const style &s, int x, int y, int width, int value, int max)
{
    draw_progress(w, s, position{x, y}, width, value, max);
}

enum class halign
{
    left,
    center,
    right
};

enum class valign
{
    top,
    middle,
    bottom
};

// Draws text inside a rectangle, and clips it to the rectangle. The text can have several lines,
// separated by '\n'. The rest of the rectangle is unchanged.
void draw_text(writer &w, const style &s, std::string_view text, position p, size sz, halign = halign::left,
               valign = valign::top);

void fill_rect(writer &w, const character &c, position p, size sz);

////////////////////////////////////////////////////////////////////////////////////////////////////
// Widgets

// Performs an action when it is clicked, when `hotkey` is pressed, or when ENTER or the space bar
// is pressed while it has the focus. The hotkey ignores case, and can be 0 for none.
class button : public widget
{
  public:
    button(widget &parent, position p, size s, char32_t hotkey, std::string_view text, const style &normal,
           const style &focus, std::function<void()> action);

    void set_text(std::string_view str);

    void draw(writer &) override;
    void key_press(char32_t) override;
    void mouse_click(position p, mouse_flags) override;
    bool can_take_focus() override;
    void grant_focus(bool) override;
    bool uses_key(char32_t) const override;

  private:
    char32_t m_key;
    style m_normal, m_focus;
    std::u32string m_text;
    std::function<void()> m_action;
    bool m_has_focus = false;
};

// One line of read-only text, which can be scrolled if it doesn't fit
class text_box : public widget
{
  public:
    text_box(widget &parent, position p, size s, const style &st, const theme &t, std::string_view str);
    void set_text(std::string_view value);
    void scroll_left();
    void scroll_right();

    void draw(writer &w) override;
    void key_press(char32_t key) override;
    void mouse_click(position p, mouse_flags) override;
    bool can_take_focus() override;
    void grant_focus(bool) override;
    bool uses_key(char32_t) const override;

  private:
    bool has_left_anchor() const;
    bool has_right_anchor() const;

    style m_style, m_button_normal, m_button_focus;
    std::u32string m_text;
    int m_hidden = 0; // The number of characters to the left of the box
    bool m_has_focus = false;
};

// An editable line of text
class text_input : public widget
{
  public:
    // `prompt` is displayed when there is no text
    text_input(widget &parent, position p, size s, const theme &t, std::string_view text = {},
               std::string_view prompt = {}, std::function<void()> change_action = {},
               std::function<void()> enter_action = {});

    // Moves the cursor to the end. Doesn't call `on_changed`.
    void set_text(std::string_view new_text);
    const std::string &get_text() const;

    std::function<void()> on_changed; // The user changed the text
    std::function<void()> on_enter;   // The user pressed ENTER

    void draw(writer &) override;
    void key_press(char32_t key) override;
    void mouse_click(position, mouse_flags) override;
    bool can_take_focus() override;
    void grant_focus(bool has_focus) override;
    bool uses_key(char32_t) const override;

  private:
    void scroll_to_cursor();

    style m_text_style, m_prompt_style;
    std::u32string m_chars, m_prompt;
    std::string m_text; // The same as m_chars
    int m_cursor = 0;   // The index in m_chars
    int m_hidden = 0;   // The number of characters to the left of the box
    bool m_has_focus = false;
};

struct progress_bar_options
{
    widget &parent;
    ansi::position position;
    ansi::size size;
    ansi::style style;
    int value = 0;
    int max_value = 100;
};

class progress_bar : public widget
{
  public:
    explicit progress_bar(const progress_bar_options &);
    void set_progress(int value, int max_value);
    void draw(writer &w) override;

  private:
    style m_style;
    int m_value, m_max_value;
};

////////////////////////////////////////////////////////////////////////////////////////////////////
// Invisible widgets, which call a function when something happens

class key_command : public widget
{
  public:
    key_command(widget &parent, char32_t key, std::function<void()> cmd);
    void key_press(char32_t key) override;

  private:
    char32_t m_key;
    std::function<void()> m_function;
};

class move_command : public widget
{
  public:
    move_command(widget &parent, std::function<void(position, mouse_flags)>);
    void mouse_move(position, mouse_flags) override;

  private:
    std::function<void(position, mouse_flags)> m_function;
};

class click_command : public widget
{
  public:
    click_command(widget &parent, std::function<void(position, mouse_flags)>);
    void mouse_click(position, mouse_flags) override;

  private:
    std::function<void(position, mouse_flags)> m_function;
};

class scroll_command : public widget
{
  public:
    scroll_command(widget &parent, std::function<void(position, mouse_flags)>);
    void mouse_scroll(position, mouse_flags) override;

  private:
    std::function<void(position, mouse_flags)> m_function;
};

class resize_command : public widget
{
  public:
    resize_command(widget &parent, std::function<void(size)>);
    void on_resize(size) override;

  private:
    std::function<void(size)> m_function;
};

// Call set_timer() to start or stop the timer. Each timer has its own interval.
class timer : public widget
{
  public:
    timer(widget &parent, std::function<void()> command);
    void on_timer() override;

  private:
    std::function<void()> m_command;
};

} // namespace cutty::ansi
