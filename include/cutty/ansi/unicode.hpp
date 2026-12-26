#pragma once

#include "common.hpp"

#include <iosfwd>
#include <string_view>

namespace cutty::ansi
{

// Braille
//    char32_t codepoint = 0x2800 + bitmap;

    void write_utf8(char32_t ch, std::ostream &os);

    // Removes the first character from a non-empty string.
    // Invalid bytes are returned as U+FFFD.
    char32_t read_utf8(std::string_view &str);

    character pixel(colour c);
    character pixel(colour c1, colour c2);
    character pixel(colour c[8]);



}
