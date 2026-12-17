#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#else
#define _DEFAULT_SOURCE
#endif

#include "editor.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

int term_enable_raw_mode(EditorConfig *E) {
    if (!isatty(STDIN_FILENO)) {
        return -1;
    }
    if (tcgetattr(STDIN_FILENO, &E->orig_termios) == -1) {
        return -1;
    }
    struct termios raw = E->orig_termios;
    raw.c_iflag &= (tcflag_t)~(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
    raw.c_oflag &= (tcflag_t)~(OPOST);
    raw.c_cflag |= (tcflag_t)(CS8);
    raw.c_lflag &= (tcflag_t)~(ECHO | ICANON | IEXTEN | ISIG);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 1;
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) == -1) {
        return -1;
    }
    E->raw_enabled = 1;
    return 0;
}

void term_disable_raw_mode(EditorConfig *E) {
    if (E->raw_enabled) {
        (void)tcsetattr(STDIN_FILENO, TCSAFLUSH, &E->orig_termios);
        E->raw_enabled = 0;
    }
}

int term_get_window_size(int *rows, int *cols) {
    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == -1 || ws.ws_col == 0) {
        *rows = 24;
        *cols = 80;
        return -1;
    }
    *rows = (ws.ws_row > 2) ? (int)(ws.ws_row - 2) : 22;
    *cols = (int)ws.ws_col;
    return 0;
}

int term_read_key(int fd) {
    char c = '\0';
    ssize_t nread;
    while ((nread = read(fd, &c, 1U)) != 1) {
        if (nread == -1 && errno != EAGAIN) {
            return -1;
        }
        if (nread == 0) {
            return 0;
        }
    }
    if (c == '\x1b') {
        char seq[3] = {0, 0, 0};
        if (read(fd, &seq[0], 1U) != 1 || read(fd, &seq[1], 1U) != 1) {
            return '\x1b';
        }
        if (seq[0] == '[') {
            if (seq[1] >= '0' && seq[1] <= '9') {
                if (read(fd, &seq[2], 1U) == 1 && seq[2] == '~') {
                    switch (seq[1]) {
                        case '3':
                            return KEY_DEL;
                        case '5':
                            return KEY_PAGE_UP;
                        case '6':
                            return KEY_PAGE_DOWN;
                        default:
                            break;
                    }
                }
            } else {
                switch (seq[1]) {
                    case 'A':
                        return KEY_ARROW_UP;
                    case 'B':
                        return KEY_ARROW_DOWN;
                    case 'C':
                        return KEY_ARROW_RIGHT;
                    case 'D':
                        return KEY_ARROW_LEFT;
                    default:
                        break;
                }
            }
        }
        return '\x1b';
    }
    return (unsigned char)c;
}

void term_refresh_screen(EditorConfig *E) {
    char frame[16384];
    size_t pos = 0U;
    pos += (size_t)snprintf(frame + pos, sizeof(frame) - pos, "\x1b[?25l\x1b[H");
    for (int y = 0; y < E->screenrows && pos + 256U < sizeof(frame); y++) {
        size_t filerow = (size_t)y + E->rowoff;
        if (filerow >= E->numrows) {
            pos += (size_t)snprintf(frame + pos, sizeof(frame) - pos, "~\x1b[K\r\n");
        } else {
            const EditorRow *r = &E->row[filerow];
            size_t len = (r->rsize > (size_t)E->screencols) ? (size_t)E->screencols : r->rsize;
            pos += (size_t)snprintf(frame + pos, sizeof(frame) - pos, "%.*s\x1b[K\r\n", (int)len, r->render);
        }
    }
    pos += (size_t)snprintf(frame + pos, sizeof(frame) - pos, "\x1b[7m%s | %s\x1b[m\x1b[K\x1b[?25h",
                            E->filename != NULL ? E->filename : "[No Name]", E->statusmsg);
    (void)write(STDOUT_FILENO, frame, pos);
}

void term_run_loop(EditorConfig *E) {
    if (term_enable_raw_mode(E) != 0) {
        return;
    }
    (void)term_get_window_size(&E->screenrows, &E->screencols);
    for (;;) {
        term_refresh_screen(E);
        int c = term_read_key(STDIN_FILENO);
        if (c == 0) {
            continue;
        }
        if (c == ('q' & 0x1f)) {
            if (editor_request_quit(E)) {
                break;
            }
        } else if (c == ('s' & 0x1f)) {
            (void)editor_save(E);
        } else if (c == '\r') {
            editor_insert_newline(E);
        } else if (c == KEY_BACKSPACE_CODE || c == ('h' & 0x1f)) {
            editor_del_char(E);
        } else if (c >= 32 && c < 127) {
            editor_insert_char(E, c);
        }
    }
    term_disable_raw_mode(E);
}
