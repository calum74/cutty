#include <cutty/ansi/unicode.hpp>

#include <ostream>

namespace ancy = cutty::ansi;

namespace
{
constexpr char32_t invalid = 0xfffd;

bool is_valid(char32_t codepoint)
{
    const bool is_surrogate = codepoint >= 0xd800 && codepoint < 0xe000;
    return codepoint <= 0x10ffff && !is_surrogate;
}

void append_utf8(char32_t codepoint, std::string &out)
{
    if (!is_valid(codepoint))
        codepoint = invalid;

    if (codepoint <= 0x7F)
    {
        out += static_cast<char>(codepoint);
    }
    else if (codepoint <= 0x7FF)
    {
        out += static_cast<char>(0xC0 | (codepoint >> 6));
        out += static_cast<char>(0x80 | (codepoint & 0x3F));
    }
    else if (codepoint <= 0xFFFF)
    {
        out += static_cast<char>(0xE0 | (codepoint >> 12));
        out += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (codepoint & 0x3F));
    }
    else
    {
        out += static_cast<char>(0xF0 | (codepoint >> 18));
        out += static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (codepoint & 0x3F));
    }
}
} // namespace

void ancy::write_utf8(char32_t codepoint, std::ostream &os)
{
    const bool is_control = codepoint < ' ' || (codepoint >= 0x7f && codepoint < 0xa0);
    std::string out;
    append_utf8(is_control ? U'?' : codepoint, out);
    os << out;
}

std::u32string ancy::to_utf32(std::string_view str)
{
    std::u32string result;
    while (!str.empty())
        result += read_utf8(str);
    return result;
}

std::string ancy::to_utf8(std::u32string_view str)
{
    std::string result;
    for (auto ch : str)
        append_utf8(ch, result);
    return result;
}

char32_t ancy::read_utf8(std::string_view &str)
{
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

    const int length = first >= 0xf0 ? 3 : first >= 0xe0 ? 2 : 1;
    char32_t result = first & (0x3f >> length);
    for (int remaining = length; remaining > 0; --remaining)
    {
        if (str.empty() || (static_cast<unsigned char>(str.front()) & 0xc0) != 0x80)
        {
            return invalid;
        }
        result = (result << 6) | (static_cast<unsigned char>(str.front()) & 0x3f);
        str.remove_prefix(1);
    }

    // The same character can't be encoded using more bytes than necessary
    const char32_t smallest = length == 3 ? 0x10000 : length == 2 ? 0x800 : 0x80;
    return is_valid(result) && result >= smallest ? result : invalid;
}
