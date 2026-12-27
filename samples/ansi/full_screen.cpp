#include <cutty/ansi.hpp>

#include <chrono>
#include <format>

namespace ancy = cutty::ansi;

// A full screen form. Use TAB or the mouse to move between the widgets, and ^C or Quit to exit.

int main()
{
    ancy::window window;
    const auto &theme = ancy::default_theme();

    auto draw_background = [&] {
        auto size = window.dimensions();
        ancy::fill_rect(window, {theme.window, ' '}, {0, 0}, size);
        ancy::draw_box(window, theme.text, ancy::line_style::double_, {0, 0}, {size.w, size.h - 1});
        ancy::draw_text(window, theme.title, " Full screen sample ", {1, 0}, {size.w - 2, 1}, ancy::halign::center);
        ancy::draw_text(window, theme.text, "Name:\nCity:", {4, 3}, {8, 2});
        ancy::fill_rect(window, {theme.status, ' '}, {0, size.h - 1}, {size.w, 1});
        ancy::draw_text(window, theme.status, std::format("{}x{}  TAB: next  ENTER: select  ^C: quit", size.w, size.h),
                        {1, size.h - 1}, {size.w - 2, 1});
    };
    draw_background();

    // This is the first widget, so that the others are drawn on top of the new background
    ancy::resize_command resize(window, [&](ancy::size) { draw_background(); });

    ancy::text_input name(window, {12, 3}, {20, 1}, theme, "", "Your name");
    ancy::text_input city(window, {12, 4}, {20, 1}, theme, "", "Where you live");
    ancy::text_box greeting(window, {4, 8}, {28, 1}, theme.data_text, theme, "");
    ancy::progress_bar clock({.parent = window, .position = {4, 10}, .size = {28, 1}, .style = theme.progress});

    auto greet = [&] {
        greeting.set_text(name.get_text().empty()
                              ? "Please enter your name"
                              : std::format("Hello {}, how is the weather in {}?", name.get_text(),
                                            city.get_text().empty() ? "your city" : city.get_text()));
    };

    ancy::button ok(window, {4, 6}, {9, 1}, 'o', "Ok", theme.button_normal, theme.button_focus, greet);
    ancy::button clear(window, {14, 6}, {9, 1}, 'c', "Clear", theme.button_normal, theme.button_focus, [&] {
        name.set_text("");
        city.set_text("");
        greeting.set_text("");
    });
    ancy::button quit(window, {24, 6}, {8, 1}, 'q', "Quit", theme.x_normal, theme.x_highlight, window.quit_action());

    name.on_enter = [&] { window.set_focus(city); };
    city.on_enter = greet;

    // Timers are independent of each other and of the user
    int ticks = 0;
    ancy::timer timer(window, [&] { clock.set_progress(++ticks % 101, 100); });
    timer.set_timer(std::chrono::milliseconds(50));

    window.run();
}
