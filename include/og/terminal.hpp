// Thin terminal/console layer: enable ANSI escapes, control the cursor, and
// poll the keyboard without blocking. Windows-aware (VT mode + conio); on other
// platforms the cursor/screen helpers still emit ANSI and key polling is a
// no-op stub.
#pragma once

namespace og::term {

// Enable virtual-terminal (ANSI escape) processing on the Windows console.
// Returns true if ANSI output is available. No-op (returns true) elsewhere.
bool enable_ansi();

void hide_cursor();
void show_cursor();
void clear_screen();   // clear + move home
void move_home();      // cursor to top-left without clearing

// Non-blocking keyboard. key_available() is true when read_key() will return a
// key immediately; read_key() returns the key code, or -1 if none.
bool key_available();
int read_key();

// Common key codes returned by read_key().
inline constexpr int kKeyNone = -1;

}  // namespace og::term
