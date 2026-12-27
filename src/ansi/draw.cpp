#include <cutty/ansi/unicode.hpp>
#include <cutty/ansi/widgets.hpp>

#include <algorithm>

namespace ancy = cutty::ansi;

namespace
{
struct box_characters
{
    char32_t top_left, top, top_right, left, right, bottom_left, bottom, bottom_right;
};

box_characters get_box_characters(ancy::line_style style)
{
    switch (style)
    {
    case ancy::line_style::none:
        return {' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '};
    case ancy::line_style::ascii:
        break;
    case ancy::line_style::solid:
        return {0x2588, 0x2588, 0x2588, 0x2588, 0x2588, 0x2588, 0x2588, 0x2588};
    case ancy::line_style::double_:
        return {0x2554, 0x2550, 0x2557, 0x2551, 0x2551, 0x255a, 0x2550, 0x255d};
    case ancy::line_style::light:
        return {0x250c, 0x2500, 0x2510, 0x2502, 0x2502, 0x2514, 0x2500, 0x2518};
    case ancy::line_style::heavy:
        return {0x250f, 0x2501, 0x2513, 0x2503, 0x2503, 0x2517, 0x2501, 0x251b};
    case ancy::line_style::rounded:
        return {0x256d, 0x2500, 0x256e, 0x2502, 0x2502, 0x2570, 0x2500, 0x256f};
    case ancy::line_style::half:
        return {0x259b, 0x2580, 0x259c, 0x258c, 0x2590, 0x2599, 0x2584, 0x259f};
    }
    return {'+', '-', '+', '|', '|', '+', '-', '+'};
}

// The offset of something within a larger space. Text that doesn't fit is clipped at the end.
int align(int space, int size, int numerator)
{
    return std::max(0, (space - size) * numerator / 2);
}
} // namespace

void ancy::draw_box(writer &w, const style &s, line_style ls, position p, size sz)
{
    if (sz.w < 2 || sz.h < 2)
    {
        return;
    }

    const auto chars = get_box_characters(ls);
    const int right = p.x + sz.w - 1, bottom = p.y + sz.h - 1;

    // Draw from top to bottom, so that a raw_writer doesn't need to move back
    w.put({s, chars.top_left}, p);
    for (int x = p.x + 1; x < right; ++x)
    {
        w.put({s, chars.top}, {x, p.y});
    }
    w.put({s, chars.top_right}, {right, p.y});

    for (int y = p.y + 1; y < bottom; ++y)
    {
        w.put({s, chars.left}, {p.x, y});
        w.put({s, chars.right}, {right, y});
    }

    w.put({s, chars.bottom_left}, {p.x, bottom});
    for (int x = p.x + 1; x < right; ++x)
    {
        w.put({s, chars.bottom}, {x, bottom});
    }
    w.put({s, chars.bottom_right}, {right, bottom});
}

void ancy::draw_progress(writer &w, const style &s, position p, int width, int value, int max)
{
    character ch{.style = s};
    // Avoid overflowing with large values
    int eighths = max > 0 ? static_cast<int>(8LL * width * std::clamp(value, 0, max) / max) : 0;
    for (int i = 0; i < width; i++, eighths -= 8)
    {
        if (eighths >= 8)
        {
            ch.ch = 0x2588; // Full block
        }
        else if (eighths <= 0)
        {
            ch.ch = ' ';
        }
        else
        {
            ch.ch = 0x2590 - eighths;
        }
        w.put(ch, {p.x + i, p.y});
    }
}

void ancy::draw_text(writer &w, const style &s, std::string_view text, position p, size sz, halign h, valign v)
{
    const int lines = 1 + static_cast<int>(std::count(text.begin(), text.end(), '\n'));
    const int top = align(sz.h, lines, static_cast<int>(v));

    for (int i = 0; i < lines && top + i < sz.h; ++i)
    {
        const auto end = std::min(text.find('\n'), text.size());
        const auto line = to_utf32(text.substr(0, end));
        text.remove_prefix(std::min(end + 1, text.size()));

        const int length = static_cast<int>(line.size());
        const int left = align(sz.w, length, static_cast<int>(h));
        for (int j = 0; j < length && left + j < sz.w; ++j)
        {
            w.put({s, line[j]}, {p.x + left + j, p.y + top + i});
        }
    }
}

void ancy::fill_rect(writer &w, const character &c, position p, size sz)
{
    for (int y = p.y; y < p.y + sz.h; ++y)
    {
        for (int x = p.x; x < p.x + sz.w; ++x)
        {
            w.put(c, {x, y});
        }
    }
}
