#include <cutty/ansi/unicode.hpp>
#include <iostream>
#include <stdexcept>

namespace ancy = cutty::ansi;

void ancy::write_utf8(char32_t codepoint, std::ostream &os)
{
    if (codepoint >= 0 && codepoint < ' ')
    {
        os << "?";
        return;
    }

    // Written by ChatGPT

    if (codepoint <= 0x7F)
    {
        os << static_cast<char>(codepoint);
    }
    else if (codepoint <= 0x7FF)
    {
        os << static_cast<char>(0xC0 | (codepoint >> 6));
        os << static_cast<char>(0x80 | (codepoint & 0x3F));
    }
    else if (codepoint <= 0xFFFF)
    {
        os << static_cast<char>(0xE0 | (codepoint >> 12));
        os << static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
        os << static_cast<char>(0x80 | (codepoint & 0x3F));
    }
    else if (codepoint <= 0x10FFFF)
    {
        os << static_cast<char>(0xF0 | (codepoint >> 18));
        os << static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F));
        os << static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
        os << static_cast<char>(0x80 | (codepoint & 0x3F));
    }
    else
    {
        throw std::invalid_argument("Invalid Unicode code point");
    }
}

char32_t ancy::read_utf8(std::string_view &str)
{
    constexpr char32_t invalid = 0xfffd;

    auto first = static_cast<unsigned char>(str.front());
    str.remove_prefix(1);
    if (first < 0x80)
    {
        return first;
    }
    if (first < 0xc0 || first >= 0xf8)
    {
        return invalid;
    }

    int remaining = first >= 0xf0 ? 3 : first >= 0xe0 ? 2 : 1;
    char32_t result = first & (0x3f >> remaining);
    for (; remaining > 0; --remaining)
    {
        if (str.empty() || (static_cast<unsigned char>(str.front()) & 0xc0) != 0x80)
        {
            return invalid;
        }
        result = (result << 6) | (static_cast<unsigned char>(str.front()) & 0x3f);
        str.remove_prefix(1);
    }
    return result <= 0x10ffff ? result : invalid;
}
