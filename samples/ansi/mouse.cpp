#include <cutty/ansi.hpp>

#include <format>

namespace ancy = cutty::ansi;

// A full screen program that follows the mouse and the size of the terminal.
// Drag to draw, use the wheel to change colour, and press Q to quit.

class canvas : public ancy::widget
{
  public:
    canvas(ancy::window &w) : widget(&w), m_window(w)
    {
        status("Drag to draw, scroll to change colour, Q to quit");
    }

    void mouse_click(ancy::position p, ancy::mouse_flags f) override
    {
        paint(p, f);
    }

    void mouse_move(ancy::position p, ancy::mouse_flags f) override
    {
        paint(p, f);
        status(std::format("Position {},{}", p.x, p.y));
    }

    void mouse_scroll(ancy::position, ancy::mouse_flags f) override
    {
        m_hue = (m_hue + f.wheel_y + 6) % 6;
        status(std::format("Colour {}", m_hue + 1));
    }

    void on_resize(ancy::size s) override
    {
        ancy::fill_rect(m_window, {}, {0, 0}, s);
        status(std::format("Resized to {}x{}", s.w, s.h));
    }

  private:
    void paint(ancy::position p, ancy::mouse_flags f)
    {
        if (f.button == 0 && p.y < m_window.dimensions().h - 1)
        {
            auto colour = ancy::colour::normal(static_cast<ancy::colour::sgr_colour>(m_hue + 1));
            m_window.put({{.bg = colour}, ' '}, p);
        }
    }

    void status(std::string text)
    {
        auto [w, h] = m_window.dimensions();
        ancy::style style{.fg = ancy::colour::black, .bg = ancy::colour::white};
        ancy::fill_rect(m_window, {style, ' '}, {0, h - 1}, {w, 1});
        m_window.go_to({1, h - 1});
        m_window.text(style, text);
    }

    ancy::window &m_window;
    int m_hue = 0;
};

int main()
{
    ancy::window window;
    canvas c(window);
    ancy::key_command quit(window, 'q', window.quit_action());
    window.run();
}
