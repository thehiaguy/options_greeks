#include "og/terminal.hpp"

#include <cstdio>

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <conio.h>
#else
#  include <termios.h>
#  include <unistd.h>
#endif

namespace og::term {

bool enable_ansi() {
#if defined(_WIN32)
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (out == INVALID_HANDLE_VALUE) return false;
    DWORD mode = 0;
    if (!GetConsoleMode(out, &mode)) return false;  // e.g. output is redirected
    mode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
    return SetConsoleMode(out, mode) != 0;
#else
    return true;
#endif
}

void hide_cursor() { std::fputs("\x1b[?25l", stdout); }
void show_cursor() { std::fputs("\x1b[?25h", stdout); }
void clear_screen() { std::fputs("\x1b[2J\x1b[H", stdout); }
void move_home() { std::fputs("\x1b[H", stdout); }

#if defined(_WIN32)

bool key_available() { return _kbhit() != 0; }

int read_key() {
    if (!_kbhit()) return kKeyNone;
    return _getch();
}

#else

static int last_key_ = kKeyNone;

bool key_available() {
    termios old{};
    tcgetattr(STDIN_FILENO, &old);
    termios raw = old;
    raw.c_lflag &= ~(ICANON | ECHO);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSANOW, &raw);
    unsigned char ch = 0;
    int n = read(STDIN_FILENO, &ch, 1);
    tcsetattr(STDIN_FILENO, TCSANOW, &old);
    if (n == 1) {
        last_key_ = ch;
        return true;
    }
    return false;
}

int read_key() {
    int k = last_key_;
    last_key_ = kKeyNone;
    return k;
}

#endif

}  // namespace og::term
