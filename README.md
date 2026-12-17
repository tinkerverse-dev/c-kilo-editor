# c-kilo-editor

A compact terminal text editor implemented in C11 using POSIX `termios` raw mode and ANSI VT100 escape sequences. Core buffer manipulation, syntax highlighting, incremental search, and atomic file persistence are cleanly separated from the interactive terminal event loop so all core mechanics are testable headless.

## Features

- POSIX `termios` raw terminal mode and `TIOCGWINSZ` / ANSI window sizing
- Dynamic row buffer with character insertion, newline splitting, and backspace merging
- Syntax highlighting for C and Python (keywords, types, strings, numbers, single-line comments, C multi-line `/* ... */` comments)
- Incremental forward and reverse search with wrap-around
- Atomic saves via temporary file + `fsync` + `rename` and dirty-buffer quit protection

## Build and Test

```sh
make all
make test
make sanitize
make clean
```

## Credits

Based on `kilo` by Salvatore Sanfilippo (`BSD-2-Clause`) and the *Build Your Own Text Editor* tutorial by snaptoken (`CC-BY-4.0`). See `NOTICE` for attribution details.

## License

MIT
