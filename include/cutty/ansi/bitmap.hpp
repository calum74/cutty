#pragma once

#include "colour.hpp"
#include "common.hpp"

#include <cstddef>
#include <vector>

namespace cutty::ansi
{
class bitmap
{
  public:
    // The pixels are initially black
    explicit bitmap(size s);

    using value_type = colour;
    // Throws std::out_of_range if the position is outside of the bitmap
    colour operator[](position p) const;
    colour &operator[](position p);
    size dims() const;

  private:
    std::size_t index(position p) const;

    std::vector<colour> m_pixels;
    size m_size;
};

enum bitmap_style
{
    // Exact colours
    c_w2x1, // Two characters per pixel
    c_1x1,  // One character per pixel
    c_1x2,  // Two pixels per character

    // Approximate colours, because each character only has two
    c_2x2,     // 4 pixels per character
    c_2x3,     // 6 pixels per character (needs Unicode 13)
    c_2x4,     // 8 pixels per character (needs Unicode 16)
    c_braille, // 8 pixels per character, as dots
};

// Returns the size of the bitmap that fills the given number of characters
size bitmap_size(size characters, bitmap_style s);

// `bg` is used for the pixels beyond the edge of the bitmap
void draw_bitmap(writer &vp, position p, const bitmap &, colour bg, bitmap_style s);

} // namespace cutty::ansi
