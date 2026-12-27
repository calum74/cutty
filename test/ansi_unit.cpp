// Tests for the ANSI library that don't need a terminal

#include <cutty/ansi.hpp>
#include <cutty/test.hpp>

#include <memory>
#include <sstream>
#include <stdexcept>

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
    for (auto style : {ancy::c_w2x1, ancy::c_1x1, ancy::c_1x2, ancy::c_2x2, ancy::c_2x3, ancy::c_2x4, ancy::c_braille})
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

namespace
{
std::string change(const ancy::style &from, const ancy::style &to)
{
    std::stringstream ss;
    ancy::change_style(from, to, ss);
    return ss.str();
}

std::string utf8(char32_t ch)
{
    std::stringstream ss;
    ancy::write_utf8(ch, ss);
    return ss.str();
}

// The characters in one row
std::string row(const recorder &r, int y)
{
    std::u32string result;
    for (int x = 0; x < r.m_size.w; ++x)
        result += r.chars[x + y * r.m_size.w].ch;
    return ancy::to_utf8(result);
}

constexpr ancy::mouse_flags left_button{.valid = true, .click = true, .button = 0};

void type(ancy::window &w, std::string_view str)
{
    for (auto ch : ancy::to_utf32(str))
        w.key_press(ch);
}

// These are initialized before main(), in an unspecified order between files
const ancy::style global_style{.fg = ancy::colour::red};
static_assert(ancy::colour::red == ancy::colour::normal(ancy::colour::sgr_colour::red));
} // namespace

void test_function_keys()
{
    cy::check_equal(parse_one("\x1bOP").key, int(ancy::F1));
    cy::check_equal(parse_one("\x1bOR").key, int(ancy::F3));
    cy::check_equal(parse_one("\x1bOS").key, int(ancy::F4));
    cy::check_equal(parse_one("\x1b[11~").key, int(ancy::F1));
    cy::check_equal(parse_one("\x1b[15~").key, int(ancy::F5));
    cy::check_equal(parse_one("\x1b[17~").key, int(ancy::F6));
    cy::check_equal(parse_one("\x1b[21~").key, int(ancy::F10));
    cy::check_equal(parse_one("\x1b[24~").key, int(ancy::F12));
    auto e = parse_one("\x1b[1;2P");
    cy::check(e.key == ancy::F1 && e.shift_key());
    // A late reply with the position of the cursor isn't a key
    cy::check(parse("\x1b[3;1R").empty());
}

void test_change_style()
{
    using enum ancy::weight;
    cy::check_equal(change({}, {}), "");
    cy::check_equal(change({}, global_style), "\x1b[31m");
    cy::check_equal(change(global_style, {}), "\x1b[39m");
    cy::check_equal(change({.weight = heavy}, {.weight = light}), "\x1b[22;2m");
    cy::check_equal(change({}, {.fg = red, .weight = heavy}), "\x1b[1;38;2;255;0;0m");

    // Every attribute can be turned on and off
    const std::pair<ancy::style, std::pair<const char *, const char *>> attributes[] = {
        {{.weight = heavy}, {"1", "22"}},
        {{.weight = light}, {"2", "22"}},
        {{.underline = ancy::underline::single_line}, {"4", "24"}},
        {{.underline = ancy::underline::double_line}, {"21", "24"}},
        {{.blink = ancy::blink::slow}, {"5", "25"}},
        {{.blink = ancy::blink::fast}, {"6", "25"}},
        {{.frame = ancy::frame::boxed}, {"51", "54"}},
        {{.frame = ancy::frame::encircled}, {"52", "54"}},
        {{.strikethrough = true}, {"9", "29"}},
        {{.overline = true}, {"53", "55"}},
        {{.italic = true}, {"3", "23"}},
        {{.reverse = true}, {"7", "27"}},
        {{.conceal = true}, {"8", "28"}}};
    for (auto &[style, codes] : attributes)
    {
        cy::check_equal(change({}, style), std::string("\x1b[") + codes.first + "m");
        cy::check_equal(change(style, {}), std::string("\x1b[") + codes.second + "m");
    }
}

void test_raw_sequences()
{
    auto output = [](auto &&fn) {
        std::stringstream ss;
        fn(ss);
        return ss.str();
    };
    cy::check_equal(output([](auto &os) { ancy::set_cursor(ancy::steady_bar, os); }), "\x1b[6 q");
    cy::check_equal(output([](auto &os) { ancy::move_to_absolute({3, 4}, os); }), "\x1b[4;3H");
    cy::check_equal(output([](auto &os) { ancy::save_cursor(os); }), "\x1b\x37");
    cy::check_equal(output([](auto &os) { ancy::restore_cursor(os); }), "\x1b\x38");
    cy::check_equal(output([](auto &os) { ancy::clear_line(os); }), "\x1b[2K");
    cy::check_equal(output([](auto &os) { ancy::clear_to_end_of_line(os); }), "\x1b[K");
}

void test_colour_limits()
{
    // There isn't a bright default colour
    cy::check(ancy::colour::terminal_default.bright() == ancy::colour::terminal_default);
    cy::check(ancy::colour::bright(ancy::colour::sgr_colour::terminal_default) == ancy::colour{});
    cy::check(ancy::colour::red.bright() == ancy::colour::bright(ancy::colour::sgr_colour::red));
    cy::check(ancy::colour::grey(200) == ancy::colour::grey(23));
    cy::check(ancy::colour::six_cube(9, 0, 6) == ancy::colour::six_cube(5, 0, 5));
}

void test_unicode()
{
    for (char32_t ch : {U'a', U'\u00e9', U'\u20ac', U'\ud7ff', U'\ue000', U'\U0001f600', U'\U0010ffff'})
    {
        auto str = utf8(ch);
        std::string_view view = str;
        cy::check_equal(int(ancy::read_utf8(view)), int(ch));
        cy::check(view.empty());
    }

    // Control characters could move the cursor
    cy::check_equal(utf8('\x1b'), "?");
    cy::check_equal(utf8(0x7f), "?");
    cy::check_equal(utf8(0x9b), "?");
    // Invalid characters
    cy::check_equal(utf8(0xd800), "\xef\xbf\xbd");
    cy::check_equal(utf8(ancy::UP), "\xef\xbf\xbd");
    // Too many bytes for '/', and a surrogate
    cy::check(ancy::to_utf32("\xc0\xaf") == U"\ufffd");
    cy::check(ancy::to_utf32("\xed\xa0\x80") == U"\ufffd");
    cy::check(ancy::to_utf32("\xc3\xa9t\xc3\xa9") == U"\u00e9t\u00e9");
    cy::check_equal(ancy::to_utf8(U"\u00e9t\u00e9"), "\xc3\xa9t\xc3\xa9");
}

// Both writers behave in the same way
void test_writers()
{
    std::stringstream ss1, ss2;
    ancy::raw_writer raw(ss1);
    ancy::window window({10, 4}, ss2);
    for (ancy::writer *w : {static_cast<ancy::writer *>(&raw), static_cast<ancy::writer *>(&window)})
    {
        w->go_to({2, 1});
        w->text("\xc3\xa9x");
        cy::check(w->current_position() == ancy::position{4, 1});
        w->put({.ch = 'x'});
        cy::check(w->current_position() == ancy::position{5, 1});
        w->text("a\nb");
        cy::check(w->current_position() == ancy::position{1, 2});
        w->endl();
        cy::check(w->current_position() == ancy::position{0, 3});
    }

    // Text with a specific style doesn't change the current style
    ss1.str("");
    raw.apply({.fg = red});
    raw.text({.fg = green}, "a");
    raw.text("b");
    cy::check_equal(ss1.str(), "\x1b[38;2;255;0;0m\x1b[38;2;0;255;0ma\x1b[38;2;255;0;0mb");
}

void test_window_output()
{
    std::stringstream ss;
    ancy::window w({5, 2}, ss);
    cy::check_equal(ss.str(), "\r\n\r\n");

    // Nothing is output until flush()
    ss.str("");
    w.go_to({1, 1});
    w.text("ab");
    w.show_cursor({3, 1});
    cy::check_equal(ss.str(), "");
    w.flush();
    cy::check_equal(ss.str(), "\x1b[?25l\x1b[1C\x1b[1Aab\x1b[0m\x1b[?25h");

    // Only the differences are output
    ss.str("");
    w.go_to({1, 1});
    w.text("ab");
    w.flush();
    cy::check_equal(ss.str(), "");

    // The cursor is parked underneath the window
    w.hide_cursor();
    w.flush();
    cy::check_equal(ss.str(), "\r\x1b[1B\x1b[?25l");

    // Clipped
    ss.str("");
    for (auto p : {ancy::position{-1, 0}, {5, 0}, {0, -1}, {0, 2}})
        w.put({.ch = 'x'}, p);
    w.flush();
    cy::check_equal(ss.str(), "");
}

void test_cursor_is_restored()
{
    std::stringstream ss;
    {
        ancy::window w({5, 1}, ss);
        w.hide_cursor();
        w.flush();
        ss.str("");
    }
    cy::check_equal(ss.str(), "\x1b[?25h");
}

void test_draw_box()
{
    recorder r({4, 3});
    ancy::draw_box(r, {}, ancy::line_style::ascii, {0, 0}, {4, 3});
    cy::check_equal(row(r, 0), "+--+");
    cy::check_equal(row(r, 1), "|  |");
    cy::check_equal(row(r, 2), "+--+");
    ancy::draw_box(r, {}, ancy::line_style::rounded, {0, 0}, {4, 3});
    cy::check_equal(row(r, 0), ancy::to_utf8(U"\u256d\u2500\u2500\u256e"));
    cy::check_equal(row(r, 1), ancy::to_utf8(U"\u2502  \u2502"));
    cy::check_equal(row(r, 2), ancy::to_utf8(U"\u2570\u2500\u2500\u256f"));
    r.count = 0;
    ancy::draw_box(r, {}, ancy::line_style::light, {0, 0}, {1, 3}); // Too small
    cy::check_equal(r.count, 0);
}

void test_draw_text()
{
    using enum ancy::halign;
    using enum ancy::valign;
    recorder r({7, 3});
    ancy::draw_text(r, {}, "a\xc3\xa9\nb", {0, 0}, {7, 3}, right, bottom);
    cy::check_equal(row(r, 0), "       ");
    cy::check_equal(row(r, 1), "     a\xc3\xa9");
    cy::check_equal(row(r, 2), "      b");
    ancy::draw_text(r, {}, "mid", {0, 0}, {7, 3}, center, middle);
    cy::check_equal(row(r, 1), "  mida\xc3\xa9");
    // Clipped to the rectangle
    ancy::draw_text(r, {}, "long\n2\n3", {1, 0}, {2, 2}, center, middle);
    cy::check_equal(row(r, 0), " lo    ");
    cy::check_equal(row(r, 1), " 2mida\xc3\xa9");
    cy::check_equal(row(r, 2), "      b");
}

void test_bitmap_default_colour()
{
    // The default foreground colour isn't the default background colour, so it must not be used to
    // draw pixels
    const ancy::colour none;
    for (auto style : {ancy::c_1x2, ancy::c_2x2, ancy::c_2x3, ancy::c_2x4, ancy::c_braille})
    {
        auto [w, h] = ancy::bitmap_size({1, 1}, style);
        for (int mask = 0; mask < (1 << (w * h)); ++mask)
        {
            ancy::bitmap b({w, h});
            for (int i = 0; i < w * h; ++i)
                b[{i % w, i / w}] = mask & (1 << i) ? red : none;
            recorder r({1, 1});
            draw_bitmap(r, {0, 0}, b, none, style);
            auto ch = r.chars[0];
            cy::check(ch.ch == ' ' || ch.style.fg == red);
            cy::check((ch.ch == ' ') == (mask == 0 || (mask == (1 << (w * h)) - 1 && style != ancy::c_1x2)));
        }
    }

    // Default above red
    ancy::bitmap b({1, 2});
    b[{0, 0}] = none;
    b[{0, 1}] = red;
    recorder r({1, 1});
    draw_bitmap(r, {0, 0}, b, none, ancy::c_1x2);
    cy::check_equal(int(r.chars[0].ch), 0x2584);
    cy::check(r.chars[0].style.bg == none);
}

void test_bitmap_range()
{
    ancy::bitmap b({2, 2});
    for (auto p : {ancy::position{2, 0}, {-1, 1}, {0, 2}, {0, -1}})
        cy::check_throws<std::out_of_range>([&] { b[p] = red; });
}

void test_button()
{
    recorder w({10, 3});
    int pressed = 0;
    auto press = [&] { ++pressed; };
    ancy::button b(w, {0, 0}, {10, 3}, 'C', "Click", {}, {.reverse = true}, press);

    // The text is only on one line, and only the first letter that matches is underlined
    cy::check_equal(row(w, 0), "          ");
    cy::check_equal(row(w, 1), "  Click   ");
    cy::check_equal(row(w, 2), "          ");
    cy::check(w.chars[12].style.underline == ancy::underline::single_line);
    cy::check(w.chars[15].style.underline == ancy::underline::none);

    type(w, "cC");
    cy::check_equal(pressed, 2);

    // These need the focus
    type(w, " \r");
    cy::check_equal(pressed, 2);
    w.set_focus(b);
    cy::check(w.chars[0].style.reverse);
    type(w, " \r");
    cy::check_equal(pressed, 4);

    w.mouse_click({9, 2}, left_button);
    cy::check_equal(pressed, 5);
    w.mouse_click({9, 2}, {.valid = true, .click = true, .button = 2});
    w.mouse_click({10, 2}, left_button);
    cy::check_equal(pressed, 5);

    b.set_text("Much too long");
    cy::check_equal(row(w, 1), "Much too l");
}

void test_shortcuts_with_focus()
{
    recorder w({20, 3});
    int q = 0, x = 0;
    ancy::text_input input(w, {0, 0}, {10, 1}, ancy::default_theme());
    ancy::button other(w, {0, 1}, {5, 1}, 'o', "Other", {}, {}, {});
    ancy::button quit(w, {6, 1}, {5, 1}, 'q', "Quit", {}, {}, [&] { ++q; });
    ancy::key_command command(w, 'x', [&] { ++x; });

    // Another widget has the focus
    w.set_focus(other);
    type(w, "qx");
    cy::check_equal(q, 1);
    cy::check_equal(x, 1);
    cy::check_equal(input.get_text(), "");

    // Except when typing
    w.set_focus(input);
    type(w, "qx");
    cy::check_equal(q, 1);
    cy::check_equal(x, 1);
    cy::check_equal(input.get_text(), "qx");
}

void test_change_focus()
{
    recorder w({20, 3});
    int pressed = 0;
    ancy::button b1(w, {0, 0}, {5, 1}, 0, "1", {}, {}, [&] { pressed = 1; });
    ancy::key_command not_focusable(w, 'x', [] {});
    ancy::button b2(w, {0, 1}, {5, 1}, 0, "2", {}, {}, [&] { pressed = 2; });
    ancy::button b3(w, {0, 2}, {5, 1}, 0, "3", {}, {}, [&] { pressed = 3; });
    auto focus = [&] {
        w.key_press(ancy::ENTER);
        return pressed;
    };

    for (int expected : {1, 2, 3, 1})
    {
        w.key_press(ancy::TAB);
        cy::check_equal(focus(), expected);
    }
    for (int expected : {3, 2, 1, 3})
    {
        w.key_press(ancy::BACK_TAB);
        cy::check_equal(focus(), expected);
    }
    w.mouse_move({1, 1}, {});
    cy::check_equal(focus(), 2);

    // If nothing can take the focus, widgets are sent all keys
    recorder w2({1, 1});
    int tabs = 0;
    ancy::key_command tab(w2, ancy::TAB, [&] { ++tabs; });
    w2.key_press(ancy::TAB);
    cy::check_equal(tabs, 1);
}

void test_text_box()
{
    recorder w({6, 1});
    ancy::text_box t(w, {0, 0}, {6, 1}, {}, ancy::default_theme(), "abcdefghijk");
    std::string seen = row(w, 0);
    cy::check_equal(seen, "abcde>");
    cy::check(t.can_take_focus());
    w.set_focus(t);
    w.key_press(ancy::RIGHT);
    cy::check_equal(row(w, 0), "<fghi>");
    w.mouse_click({5, 0}, left_button);
    cy::check_equal(row(w, 0), "<jk   ");
    w.key_press(ancy::RIGHT); // Already at the end
    cy::check_equal(row(w, 0), "<jk   ");
    w.mouse_click({0, 0}, left_button);
    w.key_press(ancy::LEFT);
    cy::check_equal(row(w, 0), "abcde>");

    // Text that fits doesn't scroll, and characters aren't bytes
    t.set_text("\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9");
    cy::check(!t.can_take_focus());
    t.scroll_right();
    cy::check_equal(row(w, 0), "\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9");
}

void test_text_input()
{
    recorder w({6, 1});
    int changed = 0, entered = 0;
    ancy::text_input t(w, {0, 0}, {6, 1}, ancy::default_theme(), "", "Name", [&] { ++changed; }, [&] { ++entered; });
    cy::check_equal(row(w, 0), "Name  ");
    w.set_focus(t);

    type(w, "a\xc3\xa9"
            "c");
    cy::check_equal(t.get_text(), "a\xc3\xa9"
                                  "c");
    cy::check_equal(changed, 3);
    w.key_press(ancy::BACKSPACE);
    w.key_press(ancy::BACKSPACE); // Removes the whole character
    cy::check_equal(t.get_text(), "a");

    // Editing in the middle
    type(w, "cd");
    w.key_press(ancy::LEFT);
    w.key_press(ancy::LEFT);
    type(w, "b");
    cy::check_equal(t.get_text(), "abcd");
    w.key_press(ancy::DEL);
    cy::check_equal(t.get_text(), "abd");
    w.key_press(ancy::HOME);
    w.key_press(ancy::BACKSPACE); // Nothing to delete
    type(w, "_");
    w.key_press(ancy::END);
    w.key_press(ancy::DEL);
    type(w, "!");
    cy::check_equal(t.get_text(), "_abd!");
    w.mouse_click({1, 0}, left_button);
    type(w, "-");
    cy::check_equal(t.get_text(), "_-abd!");

    changed = 0;
    w.key_press(ancy::ENTER);
    w.key_press(ancy::PAGE_UP);
    t.set_text("x");
    cy::check_equal(entered, 1);
    cy::check_equal(changed, 0);

    // The actions are optional
    ancy::text_input t2(w, {0, 0}, {6, 1}, ancy::default_theme());
    w.set_focus(t2);
    type(w, "z\r");
    cy::check_equal(t2.get_text(), "z");
}

// Remembers where the cursor is
class cursor_recorder : public recorder
{
  public:
    using recorder::recorder;
    void show_cursor(ancy::position p) override
    {
        cursor = p;
    }
    ancy::position cursor;
};

void test_text_input_scrolling()
{
    cursor_recorder w({5, 1});
    ancy::text_input t(w, {0, 0}, {5, 1}, ancy::default_theme());
    w.set_focus(t);
    type(w, "abcdefgh");
    cy::check_equal(row(w, 0), "<fgh ");
    cy::check_equal(w.cursor.x, 4);

    // The cursor is always on the character that would be deleted
    std::string_view text = "abcdefgh";
    auto check = [&](int i) {
        cy::check(w.cursor.x >= 0 && w.cursor.x < 5);
        cy::check_equal(char(w.chars[w.cursor.x].ch), i < 8 ? text[i] : ' ');
    };
    for (int i = 7; i >= 0; --i)
    {
        w.key_press(ancy::LEFT);
        check(i);
    }
    cy::check_equal(row(w, 0), "abcd>");
    for (int i = 1; i <= 8; ++i)
    {
        w.key_press(ancy::RIGHT);
        check(i);
    }
    for (int i = 0; i < 8; ++i)
        w.key_press(ancy::BACKSPACE);
    cy::check_equal(row(w, 0), "     ");
    cy::check_equal(w.cursor.x, 0);
}

void test_move_widget()
{
    recorder w({6, 2});
    ancy::progress_bar p({.parent = w, .position = {0, 0}, .size = {2, 1}, .style = {}, .value = 1, .max_value = 1});
    cy::check(w.chars[1].ch == 0x2588 && w.chars[2].ch == ' ');
    p.set_bounds({{3, 1}, {3, 1}});
    cy::check(p.bounds() == ancy::rectangle{{3, 1}, {3, 1}});
    cy::check(w.chars[8].ch == ' ' && w.chars[9].ch == 0x2588 && w.chars[11].ch == 0x2588);

    // Widgets are drawn again after resizing
    w.chars[9] = {};
    w.on_resize({6, 2});
    cy::check(w.chars[9].ch == 0x2588);
}

void test_removing_widgets_during_events()
{
    recorder w({5, 1});
    int count = 0;
    std::unique_ptr<ancy::key_command> second;
    std::unique_ptr<ancy::key_command> third;
    ancy::key_command first(w, 'x', [&] {
        ++count;
        second.reset();
        third = std::make_unique<ancy::key_command>(w, 'x', [&] { count += 100; });
    });
    second = std::make_unique<ancy::key_command>(w, 'x', [&] { count += 10; });
    w.key_press('x');
    cy::check_equal(count, 1);
    // Including the widget with the focus
    {
        ancy::button b(w, {0, 0}, {5, 1}, 0, "", {}, {}, {});
        w.set_focus(b);
    }
    w.key_press('y');
}

void test_themes()
{
    // The ASCII theme doesn't use colour
    const auto &t = ancy::ascii_theme();
    for (auto &s : {t.window, t.title, t.text, t.data_text, t.text_input, t.disabled_text, t.button_normal,
                    t.button_focus, t.x_normal, t.x_highlight, t.status, t.progress})
        cy::check(s.fg == ancy::colour{} && s.bg == ancy::colour{});
    cy::check(t.button_normal != t.button_focus);
    cy::check(ancy::default_theme().button_normal.fg == ancy::colour::red);
}

int main(int argc, const char *argv[])
{
    return cy::test(argc, argv,
                    {test_keys,
                     test_escape,
                     test_split_sequences,
                     test_mouse,
                     test_scroll,
                     test_colours,
                     test_bitmaps,
                     test_bitmap_sizes,
                     test_cursor_at_last_column,
                     test_utf8_text,
                     test_progress,
                     test_function_keys,
                     test_change_style,
                     test_raw_sequences,
                     test_colour_limits,
                     test_unicode,
                     test_writers,
                     test_window_output,
                     test_cursor_is_restored,
                     test_draw_box,
                     test_draw_text,
                     test_bitmap_default_colour,
                     test_bitmap_range,
                     test_button,
                     test_shortcuts_with_focus,
                     test_change_focus,
                     test_text_box,
                     test_text_input,
                     test_text_input_scrolling,
                     test_move_widget,
                     test_removing_widgets_during_events,
                     test_themes});
}
