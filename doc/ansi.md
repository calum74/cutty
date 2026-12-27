# ANSI

Sample: [../samples/ansi.cpp]

Create attractive terminal-based apps, UIs, and simplify common tasks.

```c++
int main()
{
    cy::ansi::window w{{40,5}};
}
```

# Tutorial

The ANSI library is used to output colours and create attractive and easy to use text interfaces. Whilst outputting ANSI is not difficult per se, it is still useful to package this functionality.

The library is divided into:

1. The raw low level API. This is to simply send ANSI commands directly to the console.
2. The window API. This manages full screen or text output areas.
3. ANSI widgets.
4. TUI applications.

## Header file and namespace

```c++
#include <cutty/ansi.hpp>

namespace cy = cutty;
```

## Low level API

The low level API outputs ANSI sequences directly to a `std::ostream`. It does not track the current state of the terminal.

Resetting the terminal:

```c++
    cy::ansi::reset(std::cout);
```

Change colour and weight:

```c++
    cy::ansi::bold_on(std::cout);
    cy::ansi::fg_colour(cy::ansi::colour{255,128,0});
```

Colour spaces:

A colour space is used to specify how colours should be rendered, because not all terminals support colour, and colours can be turned off.

- `cs_ascii` - colour and weight information is not used
- `cs_ansi` - basic ansi colouring only
- `cs_666` - 6x6x6 colour cube is used
- `cs_rgb` - full 256 level RGB colours are used

### Styles

Styles:

```c++
    cy::ansi::change_style({}, s2, {}, std::cout);
```


The class `cy::ansi::style` describes how a character should be rendered:

- `fg` - the foreground colour
- `bg` - the background colour
- `bold` - if the text is heavy
- `faint` - if the text is light
- `underline` - if the text is underlined
- `strikethrough` if the text is strikethrough

## Unbuffered API

The class `cy::ansi::raw_writer` tracks basic information such as the cursor position and the current style. It writes directly to a `std::ostream` but you may still need to call `flush()` to ensure that changes are written to the console.

`raw_writer` does not manage a text area, but the cursor can be moved relative to its initial position which is assumed to be at the start of a new line.

```c++
// Create a raw writer, defaulting to std::cout
cy::ansi::raw_writer w;
```

### Characters

The `cy::ansi::character` represents a unicode character with a style. The `ch` field represents the code point, and the `style` field stores its style.

```c++
// Put a single character at position 10,10
w.put({.ch='x'});
w.put({.ch='y'}, {10,10});

// Set output style
w.style(s1);

// Write text in current style
w.text("Hello");

// Write text in a specific style
w.text("Hej", s2);

// Move to a given position
w.go_to({0,0});
w.text("      ");

// Remember to flush
w.flush();
```

## Window API

The window API allows you to create a text area on the screen for writing characters. The `cy::ansi::window` class is buffered and only outputs when the `flush()` methods is called, and only outputs the differences since the previous `flush()`.

Characters drawn outside of the window are are clipped.

A default-constructed `window` is full screen. It uses the alternate screen, hides the cursor, and restores the terminal when it is destroyed.

## Events

`window::run()` runs the event loop, and sends events to the widgets. Override these functions in a `widget`, or use the ready-made widgets `key_command`, `move_command`, `scroll_command`, `resize_command` and `timer`.

| Function | Called when |
|----------|-------------|
| `key_press(key)` | A key is pressed. This is a Unicode character, or a value from `key` such as `UP` or `PAGE_DOWN`. |
| `mouse_click(pos, flags)`, `mouse_release(pos, flags)` | `flags.button` is 0 (left), 1 (middle) or 2 (right) |
| `mouse_move(pos, flags)` | `flags.button` is the button being dragged, or -1 |
| `mouse_scroll(pos, flags)` | `flags.wheel_y` is +1 for up and -1 for down. `flags.wheel_x` is +1 for right and -1 for left. |
| `on_resize(size)` | The terminal changed size. A full screen window has already taken the new size, but a window with a fixed size is unchanged. |
| `on_timer()` | The interval given to `set_timer()` has passed. Other events don't delay the timer. |

The mouse flags also contain `shift`, `ctrl` and `option`, although many terminals keep some of these for themselves.

Sample: [../samples/ansi/mouse.cpp](../samples/ansi/mouse.cpp)

For a lower level interface, `cy::ansi::run()` calls a function with each `event`, and `input_parser` converts the bytes from a terminal into events.

## Threads

Windows and widgets can only be used by the thread running the event loop. Other threads can call:

- `window::post(fn)` to run a function on the event loop, for example to update a widget
- `window::quit()` and `window::has_quit()`
- `window::sleep_for(duration)`, which returns early if the window quits

```c++
std::jthread worker([&] {
    while (!window.has_quit())
    {
        int result = calculate();
        window.post([&, result] { progress.set_progress(result, 100); });
    }
});
window.run();
```

Sample: [../samples/ansi/parallel_event_loop.cpp](../samples/ansi/parallel_event_loop.cpp)

## Bitmaps

`draw_bitmap()` draws a `bitmap` in one of these styles:

| Style | Pixels per character | Colours |
|-------|----------------------|---------|
| `c_w2x1` | ½ (each pixel is two characters wide) | Exact |
| `c_1x1` | 1 | Exact |
| `c_1x2` | 2, using half blocks | Exact |
| `c_2x2` | 4, using quadrants | Approximate |
| `c_2x3` | 6, using sextants, which need a font with Unicode 13 | Approximate |
| `c_2x4` | 8, using octants, which need a font or terminal with Unicode 16 | Approximate |
| `c_braille` | 8, using Braille dots, which don't fill the character | Approximate |

A character only has a foreground and a background colour, so the approximate styles split the pixels in each character into two groups, and use the average colour of each.

`bitmap_size()` gives the size of the bitmap needed to fill an area. Pixels usually aren't square: use `get_cell_aspect()` to find the shape of a character.

Sample: [../samples/ansi/bitmap.cpp](../samples/ansi/bitmap.cpp)

## Platforms

Platform-specific code is in `src/ansi/terminal_posix.cpp` and `src/ansi/terminal_windows.cpp`. Windows needs a console that supports ANSI sequences, such as Windows Terminal.

## Tests

- `ansi_unit_test` doesn't need a terminal.
- `ansi_terminal_test` runs the event loop in a pseudo-terminal (not on Windows).
- `ansi_test` is interactive, so isn't run by `ctest`.
