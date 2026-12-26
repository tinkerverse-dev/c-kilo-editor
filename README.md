# c-kilo-editor

[![CI](https://github.com/tinkerverse-dev/c-kilo-editor/actions/workflows/ci.yml/badge.svg)](https://github.com/tinkerverse-dev/c-kilo-editor/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

A terminal text editor written in C11 using POSIX `termios` raw mode and ANSI VT100 escape sequences. Buffer editing, tab-aware cursor mapping, syntax highlighting, incremental search, viewport scrolling, and atomic file persistence are isolated from the interactive TTY loop so the entire editor core can be tested headlessly.

## Module Architecture

```text
  TTY / POSIX pipe (raw bytes & VT100 CSI sequences)
                      |
                      v
  +----------------------------------------------------+
  | src/term.c                                         |
  | raw termios, TIOCGWINSZ, term_read_key(), run loop |
  +-------------------------+--------------------------+
                            |
                            v
  +----------------------------------------------------+
  | src/editor_core.c                                  |
  | EditorRow buffer, cx <-> rx tabs, cursor/scroll,   |
  | incremental search, ANSI frame renderer,           |
  | atomic save (<file>.tmp.<pid> + fsync + rename)    |
  +-------------------------+--------------------------+
                            |
                            v
  +----------------------------------------------------+
  | src/syntax.c                                       |
  | C & Python keyword/type/number/string highlighter  |
  | and multi-line /* ... */ comment propagation       |
  +----------------------------------------------------+
```

## Keybindings and Interactive Controls

| Key | Action |
| --- | --- |
| Printable ASCII | Insert character at cursor (`cx`, `cy`) |
| `Enter` | Split current line at cursor |
| `Backspace` / `Ctrl-H` | Delete character before cursor or merge line into previous row |
| `Delete` | Delete character under cursor |
| Arrow keys / `Home` / `End` / `PageUp` / `PageDown` | Navigate buffer with line wrapping and viewport scrolling |
| `Ctrl-F` | Incremental search prompt: type to match, Arrow keys for next/previous match, `Enter` to confirm, `Esc` to cancel |
| `Ctrl-S` | Save atomically to `<filename>.tmp.<pid>`, `fsync()`, then `rename()` |
| `Ctrl-Q` | Quit immediately if clean, or require `KILO_QUIT_TIMES` (2) confirmations when dirty |

## Build and Test

```sh
make all
make test
make sanitize
make clean
```

Run interactively on a file:

```sh
./build/c_kilo path/to/file.c
```

`make test` runs 8 headless suites verifying buffer edits, 5000-byte lines and UTF-8 byte preservation, tab stop expansion (`cx <-> rx`), cursor wrapping and horizontal/vertical scrolling, C/Python syntax highlighting and multi-line comment propagation on row edits/deletes, tab-safe incremental forward/reverse search with highlight restoration, CRLF loading and atomic save error paths, POSIX pipe VT100 key parsing plus ANSI frame rendering, and interactive `Ctrl-F` incremental search prompt flows (match cycling, Backspace/Esc restore, and abrupt EOF/hangup cleanup). `make sanitize` runs all suites under AddressSanitizer and UndefinedBehaviorSanitizer.

## Design Trade-Offs and Scope

- Byte-indexed cursor model: UTF-8 multi-byte sequences are preserved verbatim across load, render, and atomic save, while column width calculations assume 1 byte per terminal column rather than full Unicode grapheme/`wcwidth` clustering.
- Stack-allocated render frame buffer (`32 KiB` in `term_refresh_screen()`): avoids per-frame heap churn for standard terminal sizes; very large terminals or high-density ANSI styling truncate cleanly at the buffer boundary.
- Focused single-buffer core: includes interactive `Ctrl-F` incremental search in the TTY loop, while omitting an undo/redo tree and multi-buffer splits.

## Credits and Attribution

Inspired by `kilo` by Salvatore Sanfilippo (`BSD-2-Clause`) and the *Build Your Own Text Editor* tutorial by snaptoken (`CC-BY-4.0`). See [`NOTICE`](NOTICE) for full attribution details.

## License

MIT
