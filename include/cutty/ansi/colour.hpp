#pragma once

#include <algorithm>
#include <cstdint>
#include <iosfwd>

namespace cutty::ansi
{
/// A text foreground or background colour
class colour
{
  public:
    /// The different SGR colour spaces
    enum class colour_space : std::uint8_t
    {
        normal, // 8 builtin colours, and the default colour
        bright, // 8 builtin colours (bright version)
        grey,   // 24 levels of greyscale
        cube,   // The 216 colour cube
        rgb     // 256 levels of RGB
    };

    /// One of the built in SGR colours
    enum class sgr_colour : std::uint8_t
    {
        black = 0,
        red = 1,
        green = 2,
        yellow = 3,
        blue = 4,
        magenta = 5,
        cyan = 6,
        white = 7,
        terminal_default = 9
    };

    /// Terminal-default colour
    constexpr colour() : colour(normal(sgr_colour::terminal_default))
    {
    }

    static constexpr colour normal(sgr_colour c)
    {
        return {colour_space::normal, static_cast<std::uint8_t>(c), 0, 0};
    }

    /// There is no bright version of the default colour, so this returns the default colour.
    static constexpr colour bright(sgr_colour c)
    {
        return normal(c).bright();
    }

    /// @param level   A number in the range [0,23]. Larger numbers are treated as 23.
    static constexpr colour grey(std::uint8_t level)
    {
        return {colour_space::grey, std::min<std::uint8_t>(level, 23), 0, 0};
    }

    /// @param r,g,b   Numbers in the range [0,5]. Larger numbers are treated as 5.
    static constexpr colour six_cube(std::uint8_t r, std::uint8_t g, std::uint8_t b)
    {
        return {colour_space::cube, std::min<std::uint8_t>(r, 5), std::min<std::uint8_t>(g, 5),
                std::min<std::uint8_t>(b, 5)};
    }

    static constexpr colour rgb(std::uint8_t r, std::uint8_t g, std::uint8_t b)
    {
        return {colour_space::rgb, r, g, b};
    }

    struct components
    {
        std::uint8_t r = 0, g = 0, b = 0;
    };

    // Returns the approximate RGB values. The actual values of the builtin colours depend
    // on the terminal, and the default colour is treated as black.
    components to_components() const;

    colour to_six_cube() const;
    colour to_greyscale() const;

    /// The bright version of a builtin colour. Other colours are unchanged.
    constexpr colour bright() const
    {
        if (m_cs == colour_space::normal && m_r < 8)
            return {colour_space::bright, m_r, m_g, m_b};
        return *this;
    }

    constexpr bool operator==(const colour &) const = default;

    void sgr_fg(std::ostream &os) const;
    void sgr_bg(std::ostream &os) const;

    // These are constant-initialized, so can be used to initialize globals
    static const colour terminal_default;
    static const colour white;
    static const colour black;
    static const colour red;
    static const colour green;
    static const colour blue;
    static const colour yellow;
    static const colour magenta;
    static const colour cyan;

  private:
    constexpr colour(colour_space cs, std::uint8_t r, std::uint8_t g, std::uint8_t b) : m_cs(cs), m_r(r), m_g(g), m_b(b)
    {
    }

    colour_space m_cs;
    std::uint8_t m_r, m_g, m_b;
};

inline constexpr colour colour::terminal_default;
inline constexpr colour colour::white = colour::normal(sgr_colour::white);
inline constexpr colour colour::black = colour::normal(sgr_colour::black);
inline constexpr colour colour::red = colour::normal(sgr_colour::red);
inline constexpr colour colour::green = colour::normal(sgr_colour::green);
inline constexpr colour colour::blue = colour::normal(sgr_colour::blue);
inline constexpr colour colour::yellow = colour::normal(sgr_colour::yellow);
inline constexpr colour colour::magenta = colour::normal(sgr_colour::magenta);
inline constexpr colour colour::cyan = colour::normal(sgr_colour::cyan);

using color = colour;
} // namespace cutty::ansi
