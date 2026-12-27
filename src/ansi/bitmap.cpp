#include <cutty/ansi/bitmap.hpp>
#include <cutty/ansi/character.hpp>
#include <cutty/ansi/writer.hpp>

#include <algorithm>
#include <array>
#include <stdexcept>
#include <utility>

namespace ancy = cutty::ansi;

ancy::bitmap::bitmap(size s) : m_pixels(s.w * s.h, colour::black), m_size(s)
{
}

ancy::colour ancy::bitmap::operator[](position p) const
{
    return m_pixels[index(p)];
}

ancy::colour &ancy::bitmap::operator[](position p)
{
    return m_pixels[index(p)];
}

std::size_t ancy::bitmap::index(position p) const
{
    if (p.x < 0 || p.x >= m_size.w || p.y < 0 || p.y >= m_size.h)
        throw std::out_of_range("Position is outside of the bitmap");
    return p.x + std::size_t(p.y) * m_size.w;
}

ancy::size ancy::bitmap::dims() const
{
    return m_size;
}

namespace
{
constexpr int max_pixels = 8;

// The number of pixels in each character
ancy::size cell_size(ancy::bitmap_style s)
{
    switch (s)
    {
    case ancy::c_1x2:
        return {1, 2};
    case ancy::c_2x2:
        return {2, 2};
    case ancy::c_2x3:
        return {2, 3};
    case ancy::c_2x4:
    case ancy::c_braille:
        return {2, 4};
    default:
        return {1, 1};
    }
}

// In the following functions, bit n of `mask` is the pixel at (n%2, n/2)

char32_t quadrant(int mask)
{
    static constexpr char32_t chars[16] = {' ',    0x2598, 0x259d, 0x2580, 0x2596, 0x258c, 0x259e, 0x259b,
                                           0x2597, 0x259a, 0x2590, 0x259c, 0x2584, 0x2599, 0x259f, 0x2588};
    return chars[mask];
}

char32_t sextant(int mask)
{
    // The sextants are in order, except for those which already existed
    switch (mask)
    {
    case 0:
        return ' ';
    case 0b010101:
        return 0x258c; // Left half
    case 0b101010:
        return 0x2590; // Right half
    case 0b111111:
        return 0x2588; // Full block
    default:
        return 0x1fb00 + mask - 1 - (mask > 0b010101) - (mask > 0b101010);
    }
}

char32_t octant(int mask)
{
    // The octants are in order, except for those which already existed
    struct existing
    {
        int mask;
        char32_t ch;
    };
    static constexpr existing chars[] = {
        {0x00, ' '},    {0x01, 0x1cea8}, {0x02, 0x1ceab}, {0x03, 0x1fb82}, {0x05, 0x2598},  {0x0a, 0x259d},
        {0x0f, 0x2580}, {0x14, 0x1fbe6}, {0x28, 0x1fbe7}, {0x3f, 0x1fb85}, {0x40, 0x1cea3}, {0x50, 0x2596},
        {0x55, 0x258c}, {0x5a, 0x259e},  {0x5f, 0x259b},  {0x80, 0x1cea0}, {0xa0, 0x2597},  {0xa5, 0x259a},
        {0xaa, 0x2590}, {0xaf, 0x259c},  {0xc0, 0x2582},  {0xf0, 0x2584},  {0xf5, 0x2599},  {0xfa, 0x259f},
        {0xfc, 0x2586}, {0xff, 0x2588}};

    char32_t result = 0x1cd00 + mask;
    for (auto &e : chars)
    {
        if (e.mask == mask)
            return e.ch;
        if (e.mask < mask)
            --result;
    }
    return result;
}

char32_t braille(int mask)
{
    // The bottom row was added later, so the bits aren't in order
    static constexpr int bits[8] = {0x01, 0x08, 0x02, 0x10, 0x04, 0x20, 0x40, 0x80};
    char32_t result = 0x2800;
    for (int i = 0; i < 8; ++i)
    {
        if (mask & (1 << i))
            result += bits[i];
    }
    return result;
}

char32_t block(int mask, ancy::bitmap_style style)
{
    switch (style)
    {
    case ancy::c_2x2:
        return quadrant(mask);
    case ancy::c_2x3:
        return sextant(mask);
    case ancy::c_2x4:
        return octant(mask);
    default:
        return braille(mask);
    }
}

using pixels = std::array<ancy::colour, max_pixels>;

// The average colour of the pixels where the bit in `mask` equals `value`
ancy::colour average(const pixels &colours, int count, int mask, bool value)
{
    int r = 0, g = 0, b = 0, n = 0;
    const ancy::colour *first = nullptr;
    bool same = true;
    for (int i = 0; i < count; ++i)
    {
        if (((mask >> i) & 1) != value)
            continue;
        auto c = colours[i].to_components();
        r += c.r;
        g += c.g;
        b += c.b;
        ++n;
        if (!first)
            first = &colours[i];
        same = same && colours[i] == *first;
    }
    // Avoid converting colours to RGB unnecessarily
    if (!first)
        return {};
    if (same)
        return *first;
    auto divide = [n](int total) { return static_cast<std::uint8_t>((total + n / 2) / n); };
    return ancy::colour::rgb(divide(r), divide(g), divide(b));
}

// A character only has two colours, so split the pixels into two groups and use the average of
// each.
ancy::character approximate(const pixels &colours, int count, ancy::bitmap_style style)
{
    // Split using the component that varies the most. Using the luminosity would miss an edge
    // between two different colours of the same brightness.
    std::array<std::array<int, max_pixels>, 3> components;
    for (int i = 0; i < count; ++i)
    {
        auto c = colours[i].to_components();
        components[0][i] = c.r;
        components[1][i] = c.g;
        components[2][i] = c.b;
    }

    int threshold = 0, widest = 0;
    const std::array<int, max_pixels> *split = nullptr;
    for (auto &component : components)
    {
        auto [min, max] = std::minmax_element(component.begin(), component.begin() + count);
        if (*max - *min > widest)
        {
            widest = *max - *min;
            threshold = *min + (widest + 1) / 2;
            split = &component;
        }
    }

    int mask = 0, on = 0;
    if (split)
    {
        for (int i = 0; i < count; ++i)
        {
            if ((*split)[i] >= threshold)
            {
                mask |= 1 << i;
                ++on;
            }
        }
    }

    // Braille dots don't fill the character, so most of the colour comes from the background
    if (on * 2 > count)
        mask ^= (1 << count) - 1;

    ancy::character ch;
    ch.style.bg = average(colours, count, mask, false);
    if (mask)
    {
        ch.style.fg = average(colours, count, mask, true);
        if (ch.style.fg == ancy::colour::terminal_default)
        {
            // The default foreground is the colour of text, so only use the default as a background
            std::swap(ch.style.fg, ch.style.bg);
            mask ^= (1 << count) - 1;
        }
        ch.ch = block(mask, style);
    }
    return ch;
}
} // namespace

ancy::size ancy::bitmap_size(size characters, bitmap_style s)
{
    if (s == c_w2x1)
        return {characters.w / 2, characters.h};
    auto cell = cell_size(s);
    return {characters.w * cell.w, characters.h * cell.h};
}

void ancy::draw_bitmap(writer &vp, position p, const bitmap &bm, colour bg, bitmap_style bs)
{
    const auto [w, h] = bm.dims();
    const auto cell = cell_size(bs);

    for (int y = 0; y < h; y += cell.h)
    {
        for (int x = 0; x < w; x += cell.w)
        {
            const position target{p.x + x / cell.w, p.y + y / cell.h};
            character ch;

            switch (bs)
            {
            case c_w2x1:
                ch.style.bg = bm[{x, y}];
                vp.put(ch, {p.x + 2 * x, p.y + y});
                vp.put(ch, {p.x + 2 * x + 1, p.y + y});
                break;

            case c_1x1:
                ch.style.bg = bm[{x, y}];
                vp.put(ch, target);
                break;

            case c_1x2:
                ch.ch = 0x2580; // Top half
                ch.style.fg = bm[{x, y}];
                ch.style.bg = y + 1 < h ? bm[{x, y + 1}] : bg;
                if (ch.style.fg == colour::terminal_default)
                {
                    // The default foreground is the colour of text, so only use the default as a
                    // background
                    std::swap(ch.style.fg, ch.style.bg);
                    ch.ch = ch.style.fg == ch.style.bg ? U' ' : 0x2584; // Bottom half
                }
                vp.put(ch, target);
                break;

            default: {
                pixels colours;
                const int count = cell.w * cell.h;
                for (int i = 0; i < count; ++i)
                {
                    position source{x + i % 2, y + i / 2};
                    colours[i] = source.x < w && source.y < h ? bm[source] : bg;
                }
                vp.put(approximate(colours, count, bs), target);
            }
            }
        }
    }
}
