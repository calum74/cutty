#pragma once

#include "style.hpp"

namespace cutty::ansi
{
// A set of styles for the widgets. The default values are the same as default_theme().
struct theme
{
    style window{.bg = colour::blue};
    style title{.fg = colour::white, .bg = colour::blue, .weight = weight::heavy};
    style text{.fg = colour::white, .bg = colour::blue};
    style data_text{.fg = colour::yellow, .bg = colour::black};
    style text_input{.fg = colour::white, .bg = colour::black};
    style disabled_text{.fg = colour::white, .bg = colour::black, .weight = weight::light};
    style button_normal{.fg = colour::red, .bg = colour::white};
    style button_focus{.fg = colour::red, .bg = colour::yellow, .weight = weight::heavy};
    style x_normal{.fg = colour::white, .bg = colour::red};
    style x_highlight{.fg = colour::white, .bg = colour::red, .weight = weight::heavy};
    style status{.fg = colour::blue, .bg = colour::white};
    style progress{.fg = colour::yellow, .bg = colour::black};
};

const theme &default_theme();

// Only uses the terminal's default colours
const theme &ascii_theme();
} // namespace cutty::ansi
