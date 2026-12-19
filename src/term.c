#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#else
#define _DEFAULT_SOURCE
#endif

#include "editor.h"

#include <errno.h>
#include <poll.h>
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
                        case '1':
                        case '7':
                            return KEY_HOME;
                        case '3':
                            return KEY_DEL;
                        case '4':
                        case '8':
                            return KEY_END;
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
                    case 'H':
                        return KEY_HOME;
                    case 'F':
                        return KEY_END;
                    default:
                        break;
                }
            }
        } else if (seq[0] == 'O') {
            switch (seq[1]) {
                case 'H':
                    return KEY_HOME;
                case 'F':
                    return KEY_END;
                default:
                    break;
            }
        }
        return '\x1b';
    }
    return (unsigned char)c;
}

void term_refresh_screen(EditorConfig *E) {
    char frame[32768];
    size_t pos = editor_render_frame(E, frame, sizeof(frame));
    size_t written = 0U;
    while (written < pos) {
        ssize_t n = write(STDOUT_FILENO, frame + written, pos - written);
        if (n <= 0) {
            break;
        }
        written += (size_t)n;
    }
}

static void search_from_saved(
    EditorConfig *E,
    size_t saved_cx,
    size_t saved_cy,
    size_t saved_coloff,
    size_t saved_rowoff,
    const char *query
) {
    if (query[0] == '\0' || E->numrows == 0U) {
        editor_clear_search(E);
        E->cx = saved_cx;
        E->cy = saved_cy;
        E->coloff = saved_coloff;
        E->rowoff = saved_rowoff;
        editor_scroll(E);
        return;
    }
    E->cy = (saved_cy == 0U) ? (E->numrows - 1U) : (saved_cy - 1U);
    if (!editor_find_next(E, query, 1)) {
        editor_clear_search(E);
        E->cx = saved_cx;
        E->cy = saved_cy;
        E->coloff = saved_coloff;
        E->rowoff = saved_rowoff;
    }
    editor_scroll(E);
}

int term_find_prompt_fd(EditorConfig *E, int fd, int refresh) {
    size_t saved_cx = E->cx;
    size_t saved_cy = E->cy;
    size_t saved_coloff = E->coloff;
    size_t saved_rowoff = E->rowoff;
    char query[96];
    size_t qlen = 0U;
    query[0] = '\0';

    for (;;) {
        char status[128];
        (void)snprintf(status, sizeof(status), "Search: %s (ESC/Arrows/Enter)", query);
        editor_set_status(E, status);
        if (refresh) {
            term_refresh_screen(E);
        }
        int c = term_read_key(fd);
        if (c < 0) {
            editor_clear_search(E);
            E->cx = saved_cx;
            E->cy = saved_cy;
            E->coloff = saved_coloff;
            E->rowoff = saved_rowoff;
            editor_set_status(E, "");
            return -1;
        }
        if (c == 0) {
            struct pollfd pfd;
            pfd.fd = fd;
            pfd.events = POLLIN;
            pfd.revents = 0;
            if (poll(&pfd, 1, 0) < 0 || (pfd.revents & (POLLHUP | POLLERR | POLLNVAL)) != 0) {
                editor_clear_search(E);
                E->cx = saved_cx;
                E->cy = saved_cy;
                E->coloff = saved_coloff;
                E->rowoff = saved_rowoff;
                editor_set_status(E, "");
                return -1;
            }
            continue;
        }
        if (c == '\r') {
            editor_clear_search(E);
            editor_set_status(E, "");
            return 0;
        }
        if (c == '\x1b' || c == ('c' & 0x1f) || c == ('q' & 0x1f)) {
            editor_clear_search(E);
            E->cx = saved_cx;
            E->cy = saved_cy;
            E->coloff = saved_coloff;
            E->rowoff = saved_rowoff;
            editor_set_status(E, "Search canceled");
            return 0;
        }
        if (c == KEY_ARROW_RIGHT || c == KEY_ARROW_DOWN) {
            if (qlen > 0U) {
                (void)editor_find_next(E, query, 1);
                editor_scroll(E);
            }
        } else if (c == KEY_ARROW_LEFT || c == KEY_ARROW_UP) {
            if (qlen > 0U) {
                (void)editor_find_next(E, query, -1);
                editor_scroll(E);
            }
        } else if (c == KEY_BACKSPACE_CODE || c == ('h' & 0x1f) || c == KEY_DEL) {
            if (qlen > 0U) {
                query[--qlen] = '\0';
                search_from_saved(E, saved_cx, saved_cy, saved_coloff, saved_rowoff, query);
            }
        } else if ((c >= 32 && c < 127) || (c >= 128 && c <= 255)) {
            if (qlen + 1U < sizeof(query)) {
                query[qlen++] = (char)c;
                query[qlen] = '\0';
                search_from_saved(E, saved_cx, saved_cy, saved_coloff, saved_rowoff, query);
            }
        }
    }
}

int term_find_prompt(EditorConfig *E) {
    return term_find_prompt_fd(E, STDIN_FILENO, 1);
}

void term_run_loop(EditorConfig *E) {
    if (term_enable_raw_mode(E) != 0) {
        return;
    }
    (void)term_get_window_size(&E->screenrows, &E->screencols);
    for (;;) {
        term_refresh_screen(E);
        int c = term_read_key(STDIN_FILENO);
        if (c < 0) {
            break;
        }
        if (c == 0) {
            struct pollfd pfd;
            pfd.fd = STDIN_FILENO;
            pfd.events = POLLIN;
            pfd.revents = 0;
            if (poll(&pfd, 1, 0) < 0 || (pfd.revents & (POLLHUP | POLLERR | POLLNVAL)) != 0) {
                break;
            }
            continue;
        }
        if (c == ('q' & 0x1f)) {
            if (editor_request_quit(E)) {
                break;
            }
        } else if (c == ('s' & 0x1f)) {
            (void)editor_save(E);
        } else if (c == ('f' & 0x1f)) {
            if (term_find_prompt(E) < 0) {
                break;
            }
        } else if (c == '\r') {
            editor_insert_newline(E);
        } else if (c == KEY_BACKSPACE_CODE || c == ('h' & 0x1f)) {
            editor_del_char(E);
        } else if (c == KEY_DEL) {
            if (E->cy < E->numrows && !(E->cy + 1U == E->numrows && E->cx == E->row[E->cy].size)) {
                editor_move_cursor(E, KEY_ARROW_RIGHT);
                editor_del_char(E);
            }
        } else if (c == KEY_ARROW_LEFT || c == KEY_ARROW_RIGHT || c == KEY_ARROW_UP
                   || c == KEY_ARROW_DOWN || c == KEY_HOME || c == KEY_END
                   || c == KEY_PAGE_UP || c == KEY_PAGE_DOWN) {
            editor_move_cursor(E, c);
        } else if (c == '\t' || (c >= 32 && c < 127) || (c >= 128 && c <= 255)) {
            editor_insert_char(E, c);
        }
    }
    term_disable_raw_mode(E);
}
