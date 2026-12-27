#pragma once

#include <iosfwd>
#include <string>
#include <string_view>

namespace cutty::ansi
{
// Writes a character as UTF-8. Control characters are written as '?', because they could move the
// cursor, and invalid characters are written as U+FFFD.
void write_utf8(char32_t ch, std::ostream &os);

// Removes the first character from a non-empty string.
// Invalid bytes are returned as U+FFFD.
char32_t read_utf8(std::string_view &str);

// Converts whole strings, where invalid characters become U+FFFD
std::u32string to_utf32(std::string_view str);
std::string to_utf8(std::u32string_view str);
} // namespace cutty::ansi
