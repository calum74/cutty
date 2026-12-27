#include <cutty/ansi.hpp>

namespace ancy = cutty::ansi;

// Functions that draw to a `writer` can be used with a raw_writer, which outputs immediately, and with
// a window, which only outputs the differences when it is flushed.

const ancy::style title{.fg = ancy::colour::yellow, .weight = ancy::weight::heavy};
const ancy::style border{.fg = ancy::colour::cyan};
const ancy::style bar{.fg = ancy::colour::green, .bg = ancy::colour::grey(6)};

void draw_boxes(ancy::writer &w)
{
    struct
    {
        const char *name;
        ancy::line_style style;
    } samples[] = {{"ascii", ancy::line_style::ascii},   {"light", ancy::line_style::light},
                   {"heavy", ancy::line_style::heavy},   {"double", ancy::line_style::double_},
                   {"round", ancy::line_style::rounded}, {"half", ancy::line_style::half}};

    int x = 0;
    for (auto &sample : samples)
    {
        ancy::draw_box(w, border, sample.style, {x, 0}, {9, 3});
        ancy::draw_text(w, title, sample.name, {x + 1, 1}, {7, 1}, ancy::halign::center);
        x += 10;
    }
    for (int i = 0; i < 6; ++i)
    {
        ancy::draw_progress(w, bar, {i * 10, 3}, 9, i + 1, 6);
    }
}

int main()
{
    // A raw writer doesn't reserve any space, so do this first
    ancy::raw_writer raw;
    for (int i = 0; i < 5; ++i)
        raw.endl();
    draw_boxes(raw);
    raw.reset();
    raw.go_to({0, 5});
    raw.flush();

    ancy::window window({60, 5});
    draw_boxes(window);
    window.flush();
}
