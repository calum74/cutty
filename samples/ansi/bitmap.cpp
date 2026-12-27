#include <cutty/ansi.hpp>

namespace ancy = cutty::ansi;

// Draws the same picture using each of the bitmap styles

int main()
{
    ancy::window window({64, 11}, std::cout);

    struct
    {
        const char *name;
        ancy::bitmap_style style;
        int x;
    } samples[] = {{"w2x1", ancy::c_w2x1, 0},       {"1x1", ancy::c_1x1, 22}, {"1x2", ancy::c_1x2, 33},
                   {"2x2", ancy::c_2x2, 44},        {"2x3", ancy::c_2x3, 55}, {"2x4", ancy::c_2x4, 0},
                   {"braille", ancy::c_braille, 11}};

    for (auto &sample : samples)
    {
        bool second_row = sample.style == ancy::c_2x4 || sample.style == ancy::c_braille;
        int y = second_row ? 6 : 0;
        ancy::size cells{sample.style == ancy::c_w2x1 ? 20 : 10, 4};

        window.go_to({sample.x, y});
        window.text(sample.name);

        // Work out how many pixels are needed to fill the area
        ancy::bitmap bitmap(ancy::bitmap_size(cells, sample.style));
        auto [w, h] = bitmap.dims();

        for (int j = 0; j < h; ++j)
        {
            for (int i = 0; i < w; ++i)
            {
                double x = (i + 0.5) / w, y = (j + 0.5) / h;
                bool in_circle = (x - 0.5) * (x - 0.5) + (y - 0.5) * (y - 0.5) < 0.2;
                bitmap[{i, j}] = in_circle ? ancy::colour::rgb(255, 200 * y, 0) : ancy::colour::rgb(0, 60, 255 * x);
            }
        }

        ancy::draw_bitmap(window, {sample.x, y + 1}, bitmap, ancy::colour::terminal_default, sample.style);
    }

    window.flush();
}
