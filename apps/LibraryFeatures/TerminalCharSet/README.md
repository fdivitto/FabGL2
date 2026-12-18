# TerminalCharSet

Prints the whole **character set** of the terminal font (codes 32 to 255) with its hexadecimal and decimal code,
one character at a time, then starts again after 10 seconds.

Useful to see which glyph corresponds to each code (box drawing characters, accented letters, symbols) when
writing programs that use the terminal.

The demo runs on its own: there are no controls.

## Screenshots

| |
|:---:|
| ![The character set with the hexadecimal and decimal codes](screenshots/terminalcharset_1.webp)<br>The character set with the hexadecimal and decimal codes |

## What it demonstrates

- `fabgl::Terminal` on a `fabgl::VGAController` (640x350)
- ANSI escape sequences to set colors, clear the screen and position the cursor
- Changing the colors with `Terminal::setForegroundColor()`

## Hardware

- VGA output (default pins)

## Build

See [Building the apps](../../../README.md#building-the-apps) in the main README.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#TerminalCharSet).
