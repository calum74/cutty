#pragma once

namespace cutty::ansi
{
struct position
{
    int x = 0, y = 0;
    friend bool operator==(position, position) = default;
};

struct size
{
    int w = 0, h = 0;
    friend bool operator==(size, size) = default;
};

constexpr position operator+(position p1, position p2)
{
    return {p1.x + p2.x, p1.y + p2.y};
}

constexpr position operator-(position p1, position p2)
{
    return {p1.x - p2.x, p1.y - p2.y};
}

struct rectangle
{
    ansi::position position;
    ansi::size size;

    friend bool operator==(const rectangle &, const rectangle &) = default;

    constexpr bool contains(ansi::position p) const
    {
        return p.x >= position.x && p.x < position.x + size.w && p.y >= position.y && p.y < position.y + size.h;
    }
};

class colour;
class writer;
struct character;
struct style;

} // namespace cutty::ansi
