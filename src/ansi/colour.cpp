#include <cutty/ansi/colour.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ostream>

namespace ancy = cutty::ansi;

void ancy::colour::sgr_fg(std::ostream &os) const
{
    if (m_cs == colour_space::normal)
    {
        os << int(30 + m_r);
    }
    else if (m_cs == colour_space::bright)
    {
        os << int(90 + m_r);
    }
    else if (m_cs == colour_space::grey)
    {
        os << "38;5;" << int(232 + m_r);
    }
    else if (m_cs == colour_space::cube)
    {
        os << "38;5;" << int(16 + 36 * m_r + 6 * m_g + m_b);
    }
    else
    {
        os << "38;2;" << int(m_r) << ";" << int(m_g) << ";" << int(m_b);
    }
}

void ancy::colour::sgr_bg(std::ostream &os) const
{
    if (m_cs == colour_space::normal)
    {
        os << int(40 + m_r);
    }
    else if (m_cs == colour_space::bright)
    {
        os << int(100 + m_r);
    }
    else if (m_cs == colour_space::grey)
    {
        os << "48;5;" << int(232 + m_r);
    }
    else if (m_cs == colour_space::cube)
    {
        os << "48;5;" << int(16 + 36 * m_r + 6 * m_g + m_b);
    }
    else
    {
        os << "48;2;" << int(m_r) << ";" << int(m_g) << ";" << int(m_b);
    }
}

namespace
{
// The intensities in the 6x6x6 colour cube
constexpr int cube_levels[6] = {0, 95, 135, 175, 215, 255};

std::uint8_t nearest_cube_level(int value)
{
    int best = 0;
    for (int i = 1; i < 6; ++i)
    {
        if (std::abs(cube_levels[i] - value) < std::abs(cube_levels[best] - value))
            best = i;
    }
    return static_cast<std::uint8_t>(best);
}
} // namespace

ancy::colour::components ancy::colour::to_components() const
{
    auto byte = [](int i) { return static_cast<std::uint8_t>(i); };
    switch (m_cs)
    {
    case colour_space::normal:
    case colour_space::bright: {
        if (m_r > 7)
            return {}; // The default colour
        // The xterm colours
        static constexpr components palette[16] = {{0, 0, 0},       {205, 0, 0},   {0, 205, 0},   {205, 205, 0},
                                                   {0, 0, 238},     {205, 0, 205}, {0, 205, 205}, {229, 229, 229},
                                                   {127, 127, 127}, {255, 0, 0},   {0, 255, 0},   {255, 255, 0},
                                                   {92, 92, 255},   {255, 0, 255}, {0, 255, 255}, {255, 255, 255}};
        return palette[m_r + (m_cs == colour_space::bright ? 8 : 0)];
    }
    case colour_space::grey:
        return {byte(8 + 10 * m_r), byte(8 + 10 * m_r), byte(8 + 10 * m_r)};
    case colour_space::cube:
        return {byte(cube_levels[m_r]), byte(cube_levels[m_g]), byte(cube_levels[m_b])};
    case colour_space::rgb:
        break;
    }
    return {m_r, m_g, m_b};
}

ancy::colour ancy::colour::to_six_cube() const
{
    auto c = to_components();
    return six_cube(nearest_cube_level(c.r), nearest_cube_level(c.g), nearest_cube_level(c.b));
}

ancy::colour ancy::colour::to_greyscale() const
{
    auto c = to_components();
    double luminosity = 0.299 * c.r + 0.587 * c.g + 0.114 * c.b;
    return grey(static_cast<std::uint8_t>(std::clamp(std::lround((luminosity - 8) / 10), 0L, 23L)));
}
