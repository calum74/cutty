#pragma once

#include "events.hpp"
#include "widget.hpp"
#include "writer.hpp"

#include <functional>
#include <memory>

namespace cutty::ansi
{

// An area of the terminal, which contains text and widgets.
//
// Nothing is displayed until flush(), which only outputs the differences. The event loop does this
// automatically after each event. Anything drawn outside of the window is clipped.
class window : public writer, public widget
{
  public:
    // A full screen window, using the alternate screen of the terminal
    window();

    // A window at the current position in the terminal, which must be at the start of a line. The
    // window should fit in the terminal.
    explicit window(size s, std::ostream &os = std::cout);

    // Restores the terminal. All of the widgets must be destroyed first.
    ~window();

    // Writer functions
    void put(const character &ch) override;
    void put(const character &ch, position p) override;
    void text(std::string_view) override;
    void text(const style &, std::string_view) override;
    void apply(const style &) override;
    void reset() override;
    void go_to(position) override;
    void endl() override;
    void flush() override;
    size dimensions() const override;
    position current_position() const override;
    void hide_cursor() override;
    void show_cursor(position p) override;
    void show_cursor() override;

    // Runs the event loop until quit() is called, or the user presses ^C.
    // After this, has_quit() is true and the event loop can't be run again.
    void run();

    // Signal to the event loop to exit
    void quit();
    bool has_quit() const;

    // Returns a function that calls quit()
    std::function<void()> quit_action();

    // Sleeps, but returns early if the window quits
    void sleep_for(std::chrono::milliseconds);

    // Runs a function on the event loop, then redraws. This, quit(), has_quit() and
    // sleep_for() are the only functions that can be called from another thread.
    void post(std::function<void()> fn);

    // Draws all of the widgets
    void draw(writer &) override;

    // Events, which are passed on to the widgets
    void key_press(char32_t ch) override;
    void mouse_click(position p, mouse_flags) override;
    void mouse_release(position p, mouse_flags) override;
    void mouse_move(position p, mouse_flags) override;
    void mouse_scroll(position p, mouse_flags) override;

    // A full screen window takes the new size, keeping its contents where possible.
    // Then notifies the widgets.
    void on_resize(size new_size) override;

    // Calls on_timer() for all widgets that haven't set their own timers
    void set_timer(std::chrono::milliseconds interval) override;
    void on_timer() override;

    // Focus
    void set_focus(widget &child) override;
    void next_focus() override;
    void prev_focus() override;

    // Used by widgets
    void add_child(widget &w) override;
    void remove_child(widget &w) override;
    void set_child_timer(widget &w, std::chrono::milliseconds interval) override;
    writer &get_writer() override;

  private:
    void run_timers();

    class impl;
    std::unique_ptr<impl> m_impl;
};
} // namespace cutty::ansi
