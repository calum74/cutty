// Tests for the ANSI library that don't need a terminal

#include <cutty/ansi.hpp>
#include <cutty/test.hpp>

#include <sstream>

namespace cy = cutty;
namespace ancy = cy::ansi;

namespace
{
std::vector<ancy::event> parse(std::string_view str)
{
    return ancy::input_parser{}.parse(str);
}

ancy::event parse_one(std::string_view str)
{
    auto events = parse(str);
    cy::check_equal(events.size(), 1u);
    return events.at(0);
}

// Records the characters written to it
class recorder : public ancy::window
{
  public:
    recorder(ancy::size s) : window(s, stream), m_size(s), chars(s.w * s.h)
    {
    }

    using window::put;
    void put(const ancy::character &ch, ancy::position p) override
    {
        cy::check(p.x >= 0 && p.x < m_size.w && p.y >= 0 && p.y < m_size.h, "Out of range");
        chars[p.x + p.y * m_size.w] = ch;
        ++count;
    }

    static inline std::stringstream stream;
    ancy::size m_size;
    std::vector<ancy::character> chars;
    int count = 0;
};

const auto red = ancy::colour::rgb(255, 0, 0);
const auto green = ancy::colour::rgb(0, 255, 0);

// Draws a bitmap that is red where mask is set, otherwise green
ancy::character draw_mask(ancy::size s, int mask, ancy::bitmap_style style)
{
    ancy::bitmap b(s);
    for (int i = 0; i < s.w * s.h; ++i)
        b[{i % s.w, i / s.w}] = mask & (1 << i) ? red : green;
    recorder r({1, 1});
    draw_bitmap(r, {0, 0}, b, {}, style);
    cy::check_equal(r.count, 1);
    return r.chars[0];
}
} // namespace

void test_keys()
{
    cy::check_equal(parse_one("a").key, 'a');
    cy::check_equal(parse_one("\r").key, int(ancy::ENTER));
    cy::check_equal(parse_one("\x1b[A").key, int(ancy::UP));
    cy::check_equal(parse_one("\x1bOB").key, int(ancy::DOWN));
    cy::check_equal(parse_one("\x1b[H").key, int(ancy::HOME));
    cy::check_equal(parse_one("\x1b[3~").key, int(ancy::DEL));
    cy::check_equal(parse_one("\x1b[Z").key, int(ancy::BACK_TAB));

    // UTF-8, including a character that was the same as the old value of UP
    cy::check_equal(parse_one("\xc3\x89").key, 0xc9);
    cy::check_equal(parse_one("\xf0\x9f\x98\x80").key, 0x1f600);

    auto e = parse_one("\x1b[1;6C"); // Ctrl+Shift
    cy::check_equal(e.key, int(ancy::RIGHT));
    cy::check(e.shift_key() && e.ctrl_key() && !e.option_key());

    e = parse_one("\x1bx");
    cy::check_equal(e.key, 'x');
    cy::check(e.option_key());

    // Unknown sequences are skipped
    cy::check_equal(parse_one("\x1b[99~\x1b[?25;1$yz").key, 'z');
}

void test_escape()
{
    ancy::input_parser p;
    cy::check(p.parse("\x1b").empty());
    cy::check(p.pending());
    auto events = p.flush();
    cy::check_equal(events.size(), 1u);
    cy::check_equal(events[0].key, int(ancy::ESC));
    cy::check(!p.pending());

    // ESC twice
    cy::check_equal(parse("\x1b\x1b").size(), 2u);
}

void test_split_sequences()
{
    // Every way of splitting a sequence gives the same result
    std::string_view str = "\x1b[<0;12;34M\xc3\x89";
    for (std::size_t i = 0; i <= str.size(); ++i)
    {
        ancy::input_parser p;
        auto events = p.parse(str.substr(0, i));
        for (auto &e : p.parse(str.substr(i)))
            events.push_back(e);
        cy::check_equal(events.size(), 2u);
        cy::check(events[0].is_mouse_click());
        cy::check_equal(events[0].x, 11);
        cy::check_equal(events[0].y, 33);
        cy::check_equal(events[1].key, 0xc9);
    }
}

void test_mouse()
{
    ancy::mouse_click click{parse_one("\x1b[<2;1;1M")};
    cy::check(click);
    cy::check_equal(click.flags().button, 2);

    ancy::mouse_release release{parse_one("\x1b[<0;1;1m")};
    cy::check(release);
    cy::check_equal(release.flags().button, 0);

    ancy::mouse_move move{parse_one("\x1b[<35;5;6M")};
    cy::check(move);
    cy::check_equal(move.flags().button, -1);
    cy::check_equal(move.pos().x, 4);
    cy::check_equal(move.pos().y, 5);

    ancy::mouse_move drag{parse_one("\x1b[<48;5;6M")}; // Ctrl
    cy::check(drag && drag.ctrl() && !drag.shift());
    cy::check_equal(drag.flags().button, 0);
}

void test_scroll()
{
    auto scroll = [](std::string_view str) {
        auto e = parse_one(str);
        cy::check(!ancy::mouse_click{e});
        ancy::mouse_scroll s{e};
        cy::check(s);
        cy::check_equal(s.flags().button, -1);
        return std::pair(s.flags().wheel_x, s.flags().wheel_y);
    };

    cy::check(scroll("\x1b[<64;1;1M") == std::pair(0, 1));
    cy::check(scroll("\x1b[<65;1;1M") == std::pair(0, -1));
    cy::check(scroll("\x1b[<66;1;1M") == std::pair(-1, 0));
    cy::check(scroll("\x1b[<67;1;1M") == std::pair(1, 0));
    cy::check(scroll("\x1b[<68;1;1M") == std::pair(0, 1)); // Shift
}

void test_colours()
{
    auto fg = [](ancy::colour c) {
        std::stringstream ss;
        c.sgr_fg(ss);
        return ss.str();
    };
    cy::check_equal(fg(ancy::colour::red), "31");
    cy::check_equal(fg(ancy::colour::bright(ancy::colour::sgr_colour::red)), "91");
    cy::check_equal(fg(ancy::colour::six_cube(5, 0, 1)), "38;5;197");
    cy::check_equal(fg(ancy::colour::rgb(1, 2, 3)), "38;2;1;2;3");
    cy::check(ancy::colour::rgb(250, 4, 90).to_six_cube() == ancy::colour::six_cube(5, 0, 1));
    cy::check(ancy::colour::rgb(255, 255, 255).to_greyscale() == ancy::colour::grey(23));
    cy::check(ancy::colour::rgb(0, 0, 0).to_greyscale() == ancy::colour::grey(0));
    cy::check(ancy::colour::rgb(108, 108, 108).to_greyscale() == ancy::colour::grey(10));
}

void test_bitmaps()
{
    // Exact styles
    recorder r({4, 2});
    ancy::bitmap b({2, 2});
    b[{1, 0}] = red;
    b[{1, 1}] = green;
    draw_bitmap(r, {0, 0}, b, {}, ancy::c_w2x1);
    cy::check(r.chars[2].style.bg == red && r.chars[3].style.bg == red);
    draw_bitmap(r, {0, 0}, b, {}, ancy::c_1x2);
    cy::check(r.chars[1].style.fg == red && r.chars[1].style.bg == green);

    // The top left pixel
    auto ch = draw_mask({2, 2}, 1, ancy::c_2x2);
    cy::check_equal(int(ch.ch), 0x2598);
    cy::check(ch.style.fg == red && ch.style.bg == green);
    cy::check_equal(int(draw_mask({2, 3}, 1, ancy::c_2x3).ch), 0x1fb00);
    cy::check_equal(int(draw_mask({2, 4}, 1, ancy::c_2x4).ch), 0x1cea8);
    cy::check_equal(int(draw_mask({2, 4}, 1, ancy::c_braille).ch), 0x2801);

    // The bottom right pixel
    cy::check_equal(int(draw_mask({2, 2}, 8, ancy::c_2x2).ch), 0x2597);
    cy::check_equal(int(draw_mask({2, 3}, 32, ancy::c_2x3).ch), 0x1fb1e);
    cy::check_equal(int(draw_mask({2, 4}, 128, ancy::c_2x4).ch), 0x1cea0);
    cy::check_equal(int(draw_mask({2, 4}, 128, ancy::c_braille).ch), 0x2880);

    // The left and right halves aren't with the other sextants
    cy::check_equal(int(draw_mask({2, 3}, 0b010101, ancy::c_2x3).ch), 0x258c);
    cy::check_equal(int(draw_mask({2, 3}, 0b101010, ancy::c_2x3).ch), 0x2590);

    // Some octants already existed, so the others aren't contiguous
    cy::check_equal(int(draw_mask({2, 4}, 0b00000100, ancy::c_2x4).ch), 0x1cd00);
    cy::check_equal(int(draw_mask({2, 4}, 0b00001111, ancy::c_2x4).ch), 0x2580);
    cy::check_equal(int(draw_mask({2, 4}, 0b01010101, ancy::c_2x4).ch), 0x258c);
    cy::check_equal(int(draw_mask({2, 4}, 0b11100000, ancy::c_2x4).ch), 0x1cdcb);

    // The colours are swapped if most pixels are on
    ch = draw_mask({2, 2}, 7, ancy::c_2x2);
    cy::check_equal(int(ch.ch), 0x2597);
    cy::check(ch.style.fg == green && ch.style.bg == red);

    // A single colour
    ch = draw_mask({2, 4}, 0, ancy::c_2x4);
    cy::check_equal(int(ch.ch), int(' '));
    cy::check(ch.style.bg == green);
}

void test_bitmap_sizes()
{
    for (auto style : {ancy::c_w2x1, ancy::c_1x1, ancy::c_1x2, ancy::c_2x2, ancy::c_2x3, ancy::c_2x4,
                       ancy::c_braille})
    {
        // bitmap_size() exactly fills the area
        recorder r({6, 4});
        ancy::bitmap b(ancy::bitmap_size({6, 4}, style));
        draw_bitmap(r, {0, 0}, b, {}, style);
        cy::check_equal(r.count, 24);

        // Bitmaps that aren't a whole number of characters
        recorder r2({6, 3});
        draw_bitmap(r2, {0, 0}, ancy::bitmap({3, 3}), {}, style);
    }
}

void test_cursor_at_last_column()
{
    // After writing to the last column, the cursor is still in the last column, so moving left by
    // a relative amount would go to the wrong place.
    std::stringstream ss;
    ancy::raw_writer w(ss);
    w.go_to({9, 0});
    w.put({.ch = 'x'});
    ss.str("");
    w.go_to({5, 1});
    cy::check_equal(ss.str(), "\r\x1b[5C\x1b[1B");
}

void test_utf8_text()
{
    std::stringstream ss;
    ancy::window w({10, 1}, ss);
    w.text("\xc3\x89!");
    ss.str("");
    w.flush();
    cy::check(ss.str().find("\xc3\x89!") != std::string::npos);

    std::string_view invalid = "\xc3";
    cy::check_equal(int(ancy::read_utf8(invalid)), 0xfffd);
    cy::check(invalid.empty());
}

void test_progress()
{
    recorder r({4, 1});
    ancy::draw_progress(r, {}, 0, 0, 4, 0, 0); // Doesn't divide by zero
    cy::check_equal(int(r.chars[0].ch), int(' '));
    ancy::draw_progress(r, {}, 0, 0, 4, 2'000'000'000, 2'000'000'000); // Doesn't overflow
    cy::check_equal(int(r.chars[3].ch), 0x2588);
    ancy::draw_progress(r, {}, 0, 0, 4, 3, 8);
    cy::check_equal(int(r.chars[1].ch), 0x258c);
}

int main(int argc, const char *argv[])
{
    return cy::test(argc, argv,
                    {test_keys, test_escape, test_split_sequences, test_mouse, test_scroll, test_colours, test_bitmaps,
                     test_bitmap_sizes, test_cursor_at_last_column, test_utf8_text, test_progress});
}
