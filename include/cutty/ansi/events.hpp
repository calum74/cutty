#pragma once

#include <cutty/ansi/common.hpp>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace cutty::ansi
{
enum class event_type
{
    key_press,
    mouse_move,
    mouse_click,
    mouse_release,
    mouse_scroll,
    timer,
    resize, // The terminal changed size. `x` and `y` are the new width and height
    wakeup  // waker::notify() was called
};

struct event
{
    event_type type;
    int key = 0, x = 0, y = 0; // For the mouse, `key` is the raw SGR button code

    bool shift = false, ctrl = false, option = false;

    bool is_key_press() const;
    bool is_mouse() const;
    bool is_mouse_move() const;
    bool is_mouse_click() const;
    bool is_mouse_release() const;
    bool is_mouse_scroll() const;
    bool is_resize() const;
    bool is_wakeup() const;
    bool is_timer() const;

    bool shift_key() const;
    bool ctrl_key() const;
    bool option_key() const;
};

struct mouse_flags
{
    bool valid : 1 = false;
    bool click : 1 = false;
    bool scroll : 1 = false;
    bool move : 1 = false;
    bool release : 1 = false;

    bool shift : 1 = false;
    bool ctrl : 1 = false;
    bool option : 1 = false;

    // The button that was pressed, released or is being held during a move:
    // 0 = left, 1 = middle, 2 = right, -1 = none
    int button = -1;

    // The direction of a scroll. Up and right are +1, down and left are -1.
    int wheel_x = 0, wheel_y = 0;
};

class key_press
{
  public:
    key_press(const event &e);
    explicit operator bool() const;
    int key() const;

  private:
    int m_key;
};

class mouse_event
{
  public:
    mouse_event(mouse_flags flags, position p);

    position pos() const;
    bool shift() const;
    bool ctrl() const;
    bool option() const;

    explicit operator bool() const;

    mouse_flags flags() const;

  protected:
    mouse_flags m_flags;
    position m_position;
};

class mouse_click : public mouse_event
{
  public:
    mouse_click(const event &e);
};

class mouse_release : public mouse_event
{
  public:
    mouse_release(const event &e);
};

class mouse_move : public mouse_event
{
  public:
    mouse_move(const event &e);
};

class mouse_scroll : public mouse_event
{
  public:
    mouse_scroll(const event &e);
};

enum key
{
    TAB = '\t',
    ENTER = '\r',
    ESC = 27,
    BACKSPACE = 127,

    // These are outside of the Unicode range, so can't clash with a character
    UP = 0x110000,
    DOWN,
    RIGHT,
    LEFT,
    HOME,
    END,
    PAGE_UP,
    PAGE_DOWN,
    INSERT,
    DEL,
    BACK_TAB,
    F1,
    F2,
    F3,
    F4,
    F5,
    F6,
    F7,
    F8,
    F9,
    F10,
    F11,
    F12
};

struct event_return
{
    bool exit = false;
    std::chrono::milliseconds timeout{};
};

// Interrupts an event loop from another thread.
class waker
{
  public:
    waker();
    ~waker();
    waker(const waker &) = delete;
    waker &operator=(const waker &) = delete;

    // Sends event_type::wakeup to the event loop. Can be called from any thread.
    // Several notifications can be combined into one event.
    void notify();

    class impl;
    impl &get_impl();

  private:
    std::unique_ptr<impl> m_impl;
};

// Converts the bytes sent by a terminal into events. Sequences can be split
// between calls to parse().
class input_parser
{
  public:
    // Mouse positions are relative to `origin`
    explicit input_parser(position origin = {1, 1});

    std::vector<event> parse(std::string_view bytes);

    // True if there is an incomplete sequence, for example after the ESC key
    bool pending() const;

    // Ends an incomplete sequence when no more input has arrived.
    std::vector<event> flush();

  private:
    enum class state
    {
        start,
        utf8,
        escape,
        csi,
        ss3
    };

    void parse(unsigned char c, std::vector<event> &out);
    void finish_csi(char final, std::vector<event> &out);

    position m_origin;
    state m_state = state::start;
    std::string m_params;
    char32_t m_codepoint = 0;
    int m_remaining = 0;
};

// Runs an event loop until `fn` returns exit = true, `stop` is requested, the
// input closes, or the user presses ^C, or ESC twice within a second.
//
// `timeout` is the interval between timer events, or 0 for no timer. Other events
// do not delay the timer.
//
// `wake` can be used to interrupt the loop. If you request a stop from another
// thread, then call wake->notify() as well.
//
// `cursor` is the absolute position of the cursor (from {1,1}), which mouse
// positions are relative to. By default, this asks the terminal.
void run(const std::function<event_return(event)> &fn, std::chrono::milliseconds timeout = {},
         std::stop_token stop = {}, waker *wake = nullptr, std::optional<position> cursor = {});

} // namespace cutty::ansi
