#define _POSIX_C_SOURCE 200809L

#include "editor.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

void editor_init(EditorConfig *E) {
    memset(E, 0, sizeof(*E));
    E->screenrows = 24;
    E->screencols = 80;
    E->quit_times = KILO_QUIT_TIMES;
}

void editor_free(EditorConfig *E) {
    if (E == NULL) {
        return;
    }
    for (size_t i = 0U; i < E->numrows; i++) {
        free(E->row[i].chars);
        free(E->row[i].render);
        free(E->row[i].hl);
    }
    free(E->row);
    free(E->filename);
    E->row = NULL;
    E->filename = NULL;
    E->numrows = 0U;
}

void editor_set_status(EditorConfig *E, const char *msg) {
    snprintf(E->statusmsg, sizeof(E->statusmsg), "%s", msg);
}

static void editor_update_row(EditorConfig *E, EditorRow *row) {
    size_t tabs = 0U;
    for (size_t j = 0U; j < row->size; j++) {
        if (row->chars[j] == '\t') {
            tabs++;
        }
    }
    free(row->render);
    row->render = (char *)malloc(row->size + tabs * (KILO_TAB_STOP - 1U) + 1U);
    if (row->render == NULL) {
        return;
    }
    size_t idx = 0U;
    for (size_t j = 0U; j < row->size; j++) {
        if (row->chars[j] == '\t') {
            row->render[idx++] = ' ';
            while (idx % KILO_TAB_STOP != 0U) {
                row->render[idx++] = ' ';
            }
        } else {
            row->render[idx++] = row->chars[j];
        }
    }
    row->render[idx] = '\0';
    row->rsize = idx;
    editor_update_syntax(E, row);
}

size_t editor_row_cx_to_rx(const EditorRow *row, size_t cx) {
    size_t rx = 0U;
    for (size_t j = 0U; j < cx && j < row->size; j++) {
        if (row->chars[j] == '\t') {
            rx += (KILO_TAB_STOP - 1U) - (rx % KILO_TAB_STOP);
        }
        rx++;
    }
    return rx;
}

void editor_insert_row(EditorConfig *E, size_t at, const char *s, size_t len) {
    if (at > E->numrows) {
        return;
    }
    EditorRow *grown = (EditorRow *)realloc(E->row, sizeof(EditorRow) * (E->numrows + 1U));
    if (grown == NULL) {
        return;
    }
    E->row = grown;
    memmove(&E->row[at + 1U], &E->row[at], sizeof(EditorRow) * (E->numrows - at));
    for (size_t j = at + 1U; j <= E->numrows; j++) {
        E->row[j].idx++;
    }

    E->row[at].idx = (int)at;
    E->row[at].size = len;
    E->row[at].rsize = 0U;
    E->row[at].chars = (char *)malloc(len + 1U);
    E->row[at].render = NULL;
    E->row[at].hl = NULL;
    E->row[at].hl_open_comment = 0;
    if (E->row[at].chars != NULL) {
        if (len > 0U) {
            memcpy(E->row[at].chars, s, len);
        }
        E->row[at].chars[len] = '\0';
    }
    E->numrows++;
    editor_update_row(E, &E->row[at]);
    E->dirty++;
}

void editor_del_row(EditorConfig *E, size_t at) {
    if (at >= E->numrows) {
        return;
    }
    free(E->row[at].chars);
    free(E->row[at].render);
    free(E->row[at].hl);
    memmove(&E->row[at], &E->row[at + 1U], sizeof(EditorRow) * (E->numrows - at - 1U));
    E->numrows--;
    for (size_t j = at; j < E->numrows; j++) {
        E->row[j].idx = (int)j;
    }
    E->dirty++;
}

static void editor_row_append_string(EditorConfig *E, EditorRow *row, const char *s, size_t len) {
    char *grown = (char *)realloc(row->chars, row->size + len + 1U);
    if (grown == NULL) {
        return;
    }
    row->chars = grown;
    memcpy(&row->chars[row->size], s, len);
    row->size += len;
    row->chars[row->size] = '\0';
    editor_update_row(E, row);
    E->dirty++;
}

void editor_row_insert_char(EditorConfig *E, EditorRow *row, size_t at, int c) {
    if (at > row->size) {
        at = row->size;
    }
    char *grown = (char *)realloc(row->chars, row->size + 2U);
    if (grown == NULL) {
        return;
    }
    row->chars = grown;
    memmove(&row->chars[at + 1U], &row->chars[at], row->size - at + 1U);
    row->size++;
    row->chars[at] = (char)c;
    editor_update_row(E, row);
    E->dirty++;
}

void editor_row_del_char(EditorConfig *E, EditorRow *row, size_t at) {
    if (at >= row->size) {
        return;
    }
    memmove(&row->chars[at], &row->chars[at + 1U], row->size - at);
    row->size--;
    editor_update_row(E, row);
    E->dirty++;
}

void editor_insert_char(EditorConfig *E, int c) {
    if (E->cy == E->numrows) {
        editor_insert_row(E, E->numrows, "", 0U);
    }
    editor_row_insert_char(E, &E->row[E->cy], E->cx, c);
    E->cx++;
    E->quit_times = KILO_QUIT_TIMES;
}

void editor_insert_newline(EditorConfig *E) {
    if (E->cx == 0U) {
        editor_insert_row(E, E->cy, "", 0U);
    } else {
        size_t right_len = E->row[E->cy].size - E->cx;
        char *right_copy = strdup(&E->row[E->cy].chars[E->cx]);
        if (right_copy == NULL) {
            return;
        }
        editor_insert_row(E, E->cy + 1U, right_copy, right_len);
        free(right_copy);
        EditorRow *row = &E->row[E->cy];
        row->size = E->cx;
        row->chars[row->size] = '\0';
        editor_update_row(E, row);
    }
    E->cy++;
    E->cx = 0U;
    E->quit_times = KILO_QUIT_TIMES;
}

void editor_del_char(EditorConfig *E) {
    if (E->cy == E->numrows || (E->cx == 0U && E->cy == 0U)) {
        return;
    }
    if (E->cx > 0U) {
        editor_row_del_char(E, &E->row[E->cy], E->cx - 1U);
        E->cx--;
    } else {
        size_t prev_len = E->row[E->cy - 1U].size;
        char *tail = strdup(E->row[E->cy].chars);
        size_t tail_len = E->row[E->cy].size;
        if (tail == NULL) {
            return;
        }
        editor_row_append_string(E, &E->row[E->cy - 1U], tail, tail_len);
        free(tail);
        editor_del_row(E, E->cy);
        E->cy--;
        E->cx = prev_len;
    }
    E->quit_times = KILO_QUIT_TIMES;
}

int editor_open(EditorConfig *E, const char *filename) {
    free(E->filename);
    E->filename = strdup(filename);
    editor_select_syntax_highlight(E, filename);

    FILE *fp = fopen(filename, "r");
    if (fp == NULL) {
        return -1;
    }

    char *line = NULL;
    size_t linecap = 0U;
    ssize_t linelen;
    while ((linelen = getline(&line, &linecap, fp)) != -1) {
        while (linelen > 0 && (line[linelen - 1] == '\n' || line[linelen - 1] == '\r')) {
            linelen--;
        }
        editor_insert_row(E, E->numrows, line, (size_t)linelen);
    }
    free(line);
    fclose(fp);
    E->dirty = 0;
    return 0;
}

static char *editor_rows_to_string(const EditorConfig *E, size_t *buflen) {
    size_t totlen = 0U;
    for (size_t j = 0U; j < E->numrows; j++) {
        totlen += E->row[j].size + 1U;
    }
    *buflen = totlen;
    char *buf = (char *)malloc(totlen + 1U);
    if (buf == NULL) {
        return NULL;
    }
    char *p = buf;
    for (size_t j = 0U; j < E->numrows; j++) {
        if (E->row[j].size > 0U) {
            memcpy(p, E->row[j].chars, E->row[j].size);
            p += E->row[j].size;
        }
        *p++ = '\n';
    }
    *p = '\0';
    return buf;
}

int editor_save(EditorConfig *E) {
    if (E->filename == NULL) {
        return -1;
    }
    size_t len = 0U;
    char *buf = editor_rows_to_string(E, &len);
    if (buf == NULL) {
        return -1;
    }

    size_t tmplen = strlen(E->filename) + 32U;
    char *tmp_path = (char *)malloc(tmplen);
    if (tmp_path == NULL) {
        free(buf);
        return -1;
    }
    snprintf(tmp_path, tmplen, "%s.tmp.%ld", E->filename, (long)getpid());

    int fd = open(tmp_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        free(tmp_path);
        free(buf);
        return -1;
    }

    size_t written = 0U;
    while (written < len) {
        ssize_t n = write(fd, buf + written, len - written);
        if (n <= 0) {
            close(fd);
            unlink(tmp_path);
            free(tmp_path);
            free(buf);
            return -1;
        }
        written += (size_t)n;
    }
    (void)fsync(fd);
    close(fd);

    if (rename(tmp_path, E->filename) != 0) {
        unlink(tmp_path);
        free(tmp_path);
        free(buf);
        return -1;
    }

    free(tmp_path);
    free(buf);
    E->dirty = 0;
    editor_set_status(E, "File written atomically");
    return 0;
}

int editor_request_quit(EditorConfig *E) {
    if (E->dirty > 0 && E->quit_times > 0) {
        editor_set_status(E, "Unsaved changes! Press quit again to confirm");
        E->quit_times--;
        return 0;
    }
    return 1;
}

int editor_find_next(EditorConfig *E, const char *query, int direction) {
    if (query == NULL || query[0] == '\0' || E->numrows == 0U) {
        return 0;
    }
    int dir = (direction < 0) ? -1 : 1;
    size_t current = E->cy;
    size_t qlen = strlen(query);

    for (size_t step = 0U; step < E->numrows; step++) {
        if (step > 0U || dir > 0) {
            current = (dir > 0) ? ((current + 1U) % E->numrows) : ((current == 0U) ? (E->numrows - 1U) : (current - 1U));
        } else {
            current = (current == 0U) ? (E->numrows - 1U) : (current - 1U);
        }
        const EditorRow *row = &E->row[current];
        const char *hit = strstr(row->render, query);
        if (hit != NULL) {
            E->cy = current;
            size_t rx = (size_t)(hit - row->render);
            E->cx = rx;
            E->rx = rx;
            for (size_t k = 0U; k < qlen && rx + k < row->rsize; k++) {
                row->hl[rx + k] = HL_MATCH;
            }
            return 1;
        }
    }
    return 0;
}
