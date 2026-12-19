#define _POSIX_C_SOURCE 200809L

#include "editor.h"

#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void test_buffer_edit_split_merge_long_and_utf8(void) {
    EditorConfig E;
    editor_init(&E);

    /* Delete at empty buffer is a safe no-op; newline on empty buffer works */
    editor_del_char(&E);
    assert(E.numrows == 0U);
    editor_insert_newline(&E);
    assert(E.numrows == 1U && E.cy == 1U && E.cx == 0U);
    editor_del_row(&E, 0U);
    E.cy = 0U;
    E.cx = 0U;

    const char *text = "hello world";
    for (size_t i = 0U; text[i] != '\0'; i++) {
        editor_insert_char(&E, text[i]);
    }
    assert(E.numrows == 1U && strcmp(E.row[0].chars, "hello world") == 0);

    E.cx = 5U;
    editor_insert_newline(&E);
    assert(E.numrows == 2U);
    assert(strcmp(E.row[0].chars, "hello") == 0);
    assert(strcmp(E.row[1].chars, " world") == 0);

    /* Backspace at column 0 merges line 1 back onto line 0 */
    E.cy = 1U;
    E.cx = 0U;
    editor_del_char(&E);
    assert(E.numrows == 1U && strcmp(E.row[0].chars, "hello world") == 0);
    assert(E.cy == 0U && E.cx == 5U);

    /* Long 5000-byte line and UTF-8 multi-byte preservation */
    char long_line[5001];
    memset(long_line, 'x', 5000U);
    long_line[5000] = '\0';
    editor_insert_row(&E, 1U, long_line, 5000U);
    assert(E.row[1].size == 5000U && E.row[1].rsize == 5000U);

    const char *utf8 = "caf\xC3\xA9 \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E";
    editor_insert_row(&E, 2U, utf8, strlen(utf8));
    assert(strcmp(E.row[2].chars, utf8) == 0);
    assert(strcmp(E.row[2].render, utf8) == 0);

    editor_free(&E);
}

static void test_tabs_and_cx_rx_mapping(void) {
    EditorConfig E;
    editor_init(&E);
    editor_insert_row(&E, 0U, "\ta\t\tbc", 6U);

    /* Tab stop = 4: '\t' -> 4, 'a' -> 5, '\t' -> 8, '\t' -> 12, "bc" -> 14 */
    const EditorRow *r = &E.row[0];
    assert(r->rsize == 14U);
    assert(editor_row_cx_to_rx(r, 0U) == 0U);
    assert(editor_row_cx_to_rx(r, 1U) == 4U);
    assert(editor_row_cx_to_rx(r, 2U) == 5U);
    assert(editor_row_cx_to_rx(r, 3U) == 8U);
    assert(editor_row_cx_to_rx(r, 4U) == 12U);
    assert(editor_row_cx_to_rx(r, 6U) == 14U);

    /* Inverse rx -> cx maps cleanly back to exact character indices */
    assert(editor_row_rx_to_cx(r, 0U) == 0U);
    assert(editor_row_rx_to_cx(r, 4U) == 1U);
    assert(editor_row_rx_to_cx(r, 5U) == 2U);
    assert(editor_row_rx_to_cx(r, 8U) == 3U);
    assert(editor_row_rx_to_cx(r, 12U) == 4U);
    assert(editor_row_rx_to_cx(r, 13U) == 5U);
    assert(editor_row_rx_to_cx(r, 14U) == 6U);

    editor_free(&E);
}

static void test_cursor_navigation_and_scrolling(void) {
    EditorConfig E;
    editor_init(&E);
    E.screenrows = 3;
    E.screencols = 10;

    editor_insert_row(&E, 0U, "short", 5U);
    editor_insert_row(&E, 1U, "0123456789abcdef", 16U);
    editor_insert_row(&E, 2U, "row2", 4U);
    editor_insert_row(&E, 3U, "row3", 4U);
    editor_insert_row(&E, 4U, "row4", 4U);

    /* END -> RIGHT wraps to next row col 0; LEFT wraps back to prev row end */
    editor_move_cursor(&E, KEY_END);
    assert(E.cy == 0U && E.cx == 5U);
    editor_move_cursor(&E, KEY_ARROW_RIGHT);
    assert(E.cy == 1U && E.cx == 0U);
    editor_move_cursor(&E, KEY_ARROW_LEFT);
    assert(E.cy == 0U && E.cx == 5U);

    /* Horizontal scroll on wide line */
    editor_move_cursor(&E, KEY_ARROW_DOWN);
    editor_move_cursor(&E, KEY_END);
    editor_scroll(&E);
    assert(E.cx == 16U && E.coloff == 7U);

    /* Moving down to shorter row clamps cx; PAGE_DOWN updates rowoff */
    editor_move_cursor(&E, KEY_ARROW_DOWN);
    assert(E.cy == 2U && E.cx == 4U);
    editor_move_cursor(&E, KEY_PAGE_DOWN);
    editor_scroll(&E);
    assert(E.cy == 5U && E.rowoff == 3U);
    editor_move_cursor(&E, KEY_PAGE_UP);
    editor_scroll(&E);
    assert(E.cy == 2U && E.rowoff == 2U);

    editor_free(&E);
}

static void test_syntax_highlighting_and_multiline_propagation(void) {
    EditorConfig E;
    editor_init(&E);
    editor_select_syntax_highlight(&E, "demo.c");
    editor_insert_row(&E, 0U, "/* block", 8U);
    editor_insert_row(&E, 1U, "still */ int x = 42.5; // end", 29U);
    editor_insert_row(&E, 2U, "const char *s = \"a\\\"b\";", 23U);

    assert(E.row[0].hl_open_comment == 1);
    assert(E.row[1].hl[0] == HL_MLCOMMENT);
    assert(E.row[1].hl[9] == HL_KEYWORD2);
    assert(E.row[1].hl[17] == HL_NUMBER && E.row[1].hl[19] == HL_NUMBER && E.row[1].hl[20] == HL_NUMBER);
    assert(E.row[1].hl[23] == HL_COMMENT);
    assert(E.row[2].hl[16] == HL_STRING && E.row[2].hl[18] == HL_STRING && E.row[2].hl[19] == HL_STRING);

    /* Deleting the comment opener row must immediately propagate syntax updates to row 0 */
    editor_del_row(&E, 0U);
    assert(E.row[0].hl[0] == HL_NORMAL);
    assert(E.row[0].hl[9] == HL_KEYWORD2);

    /* Unknown extension resets syntax cleanly */
    editor_select_syntax_highlight(&E, "notes.txt");
    assert(E.syntax == NULL && E.row[0].hl[9] == HL_NORMAL);
    editor_free(&E);

    EditorConfig P;
    editor_init(&P);
    editor_select_syntax_highlight(&P, "app.py");
    editor_insert_row(&P, 0U, "def f(): # hi", 13U);
    assert(P.row[0].hl[0] == HL_KEYWORD1);
    assert(P.row[0].hl[9] == HL_COMMENT);
    editor_free(&P);
}

static void test_incremental_search_restore_and_tab_cursor(void) {
    EditorConfig E;
    editor_init(&E);
    editor_select_syntax_highlight(&E, "search.c");
    editor_insert_row(&E, 0U, "alpha line", 10U);
    editor_insert_row(&E, 1U, "\t\tbeta target one", 17U);
    editor_insert_row(&E, 2U, "gamma target two", 16U);

    assert(editor_find_next(&E, "", 1) == 0);
    assert(editor_find_next(&E, "missing", 1) == 0);

    E.cy = 0U;
    assert(editor_find_next(&E, "target", 1) == 1);
    assert(E.cy == 1U);
    /* Two tabs expand to rx=8, "beta " adds 5 -> rx=13, cx=7 (strictly < row.size!) */
    assert(E.rx == 13U && E.cx == 7U);
    assert(E.cx < E.row[1].size && strncmp(&E.row[1].chars[E.cx], "target", 6U) == 0);
    assert(E.row[1].hl[13] == HL_MATCH);

    /* Next forward match restores previous row HL_MATCH highlight */
    assert(editor_find_next(&E, "target", 1) == 1);
    assert(E.cy == 2U && E.row[2].hl[6] == HL_MATCH);
    assert(E.row[1].hl[13] != HL_MATCH);

    /* Reverse search & wrap-around from row 0 -> row 2 */
    assert(editor_find_next(&E, "target", -1) == 1 && E.cy == 1U);
    E.cy = 0U;
    assert(editor_find_next(&E, "target", -1) == 1 && E.cy == 2U);

    editor_clear_search(&E);
    assert(E.row[2].hl[6] != HL_MATCH);
    editor_free(&E);
}

static void test_atomic_io_crlf_errors_and_dirty_quit(void) {
    EditorConfig E;
    editor_init(&E);

    /* Error paths: open missing file, save with NULL filename or nonexistent directory */
    assert(editor_open(&E, "/nonexistent_dir_xyz/file.c") == -1);
    assert(editor_save(&E) == -1);
    E.filename = strdup("/nonexistent_dir_xyz/cannot_write.c");
    assert(editor_save(&E) == -1);
    free(E.filename);
    E.filename = NULL;

    /* Write CRLF + UTF-8 file and verify clean normalization on editor_open */
    char path[256];
    snprintf(path, sizeof(path), "/tmp/c_kilo_io_%ld.c", (long)getpid());
    FILE *fp = fopen(path, "wb");
    assert(fp != NULL);
    fputs("int a = 1;\r\n// caf\xC3\xA9\r\n", fp);
    fclose(fp);

    assert(editor_open(&E, path) == 0);
    assert(E.numrows == 2U && E.dirty == 0);
    assert(strcmp(E.row[0].chars, "int a = 1;") == 0);
    assert(strcmp(E.row[1].chars, "// caf\xC3\xA9") == 0);
    assert(editor_request_quit(&E) == 1); /* clean buffer quits immediately */

    /* Edit makes buffer dirty; requires KILO_QUIT_TIMES confirmations before quitting */
    E.cy = 0U;
    E.cx = 0U;
    editor_insert_char(&E, ' ');
    assert(E.dirty > 0);
    assert(editor_request_quit(&E) == 0);
    assert(editor_request_quit(&E) == 0);
    assert(editor_request_quit(&E) == 1);

    /* Editing resets quit_times; atomic save clears dirty */
    editor_insert_char(&E, ' ');
    assert(editor_request_quit(&E) == 0);
    assert(editor_save(&E) == 0);
    assert(E.dirty == 0 && editor_request_quit(&E) == 1);
    editor_free(&E);

    /* Reopen atomically saved file and verify second open replaces rows instead of appending */
    EditorConfig E2;
    editor_init(&E2);
    assert(editor_open(&E2, path) == 0);
    assert(E2.numrows == 2U && strcmp(E2.row[0].chars, "  int a = 1;") == 0);
    assert(editor_open(&E2, path) == 0);
    assert(E2.numrows == 2U && E2.cx == 0U && E2.cy == 0U && E2.dirty == 0);
    editor_free(&E2);
    unlink(path);
}

static void test_headless_term_key_parser_and_renderer(void) {
    int fds[2];
    assert(pipe(fds) == 0);
    const char seq[] = "A\x1b[A\x1b[B\x1b[C\x1b[D\x1b[3~\x1b[5~\x1b[6~\x1b[H\x1b[F\x1bOH\x1bOF\x1b";
    ssize_t w = write(fds[1], seq, sizeof(seq) - 1U);
    assert(w == (ssize_t)(sizeof(seq) - 1U));
    close(fds[1]);

    assert(term_read_key(fds[0]) == 'A');
    assert(term_read_key(fds[0]) == KEY_ARROW_UP);
    assert(term_read_key(fds[0]) == KEY_ARROW_DOWN);
    assert(term_read_key(fds[0]) == KEY_ARROW_RIGHT);
    assert(term_read_key(fds[0]) == KEY_ARROW_LEFT);
    assert(term_read_key(fds[0]) == KEY_DEL);
    assert(term_read_key(fds[0]) == KEY_PAGE_UP);
    assert(term_read_key(fds[0]) == KEY_PAGE_DOWN);
    assert(term_read_key(fds[0]) == KEY_HOME);
    assert(term_read_key(fds[0]) == KEY_END);
    assert(term_read_key(fds[0]) == KEY_HOME);
    assert(term_read_key(fds[0]) == KEY_END);
    assert(term_read_key(fds[0]) == '\x1b');
    assert(term_read_key(fds[0]) == 0);
    close(fds[0]);

    /* Headless ANSI frame renderer emits syntax colors, tildes, status bar, cursor */
    EditorConfig E;
    editor_init(&E);
    E.screenrows = 4;
    E.screencols = 40;
    editor_select_syntax_highlight(&E, "main.c");
    editor_insert_row(&E, 0U, "return 42;", 10U);
    editor_set_status(&E, "ready");
    E.cx = 7U;

    char frame[4096];
    size_t n = editor_render_frame(&E, frame, sizeof(frame));
    assert(n > 0U);
    assert(strstr(frame, "\x1b[33mreturn") != NULL);
    assert(strstr(frame, "\x1b[31m42") != NULL);
    assert(strstr(frame, "~\x1b[K\r\n") != NULL);
    assert(strstr(frame, "ready") != NULL);
    assert(strstr(frame, "\x1b[1;8H") != NULL);

    /* Long (>256B) filename truncates status bar safely without stack over-read and preserves cursor sequence */
    char longname[300];
    memset(longname, 'x', 280U);
    longname[280] = '\0';
    free(E.filename);
    E.filename = strdup(longname);
    assert(E.filename != NULL);
    size_t n_long = editor_render_frame(&E, frame, sizeof(frame));
    assert(n_long > 0U && strstr(frame, "\x1b[1;8H\x1b[?25h") != NULL);

    /* Inserting row above active search match keeps last_match_row synchronized for clear_search */
    assert(editor_find_next(&E, "42", 1) == 1);
    assert(E.last_match_row == 0);
    editor_insert_row(&E, 0U, "int top = 0;", 12U);
    assert(E.last_match_row == 1);
    editor_clear_search(&E);
    assert(E.row[1].hl[7] == HL_NUMBER);

    editor_free(&E);
}

static void test_interactive_ctrl_f_prompt(void) {
    EditorConfig E;
    editor_init(&E);
    E.screenrows = 3;
    E.screencols = 40;
    editor_select_syntax_highlight(&E, "main.c");
    editor_insert_row(&E, 0U, "int alpha = 1;", 14U);
    editor_insert_row(&E, 1U, "int beta = 2;", 13U);
    editor_insert_row(&E, 2U, "int alpha_two = 3;", 18U);
    editor_insert_row(&E, 3U, "int gamma = 4;", 14U);

    /* Case 1: incremental match on current row, ArrowDown next, ArrowUp prev, Enter confirm */
    E.cx = 0U;
    E.cy = 0U;
    E.rowoff = 0U;
    E.coloff = 0U;
    int fds[2];
    assert(pipe(fds) == 0);
    const char *seq1 = "alpha\x1b[B\x1b[A\r";
    size_t len1 = strlen(seq1);
    assert(write(fds[1], seq1, len1) == (ssize_t)len1);
    close(fds[1]);
    assert(term_find_prompt_fd(&E, fds[0], 0) == 0);
    close(fds[0]);
    assert(E.cy == 0U && E.cx == 4U);
    assert(E.last_match_row == -1);
    assert(E.row[0].hl[4] != HL_MATCH);

    /* Step forward to second match with ArrowDown and confirm */
    assert(pipe(fds) == 0);
    const char *seq1b = "alpha\x1b[B\r";
    size_t len1b = strlen(seq1b);
    assert(write(fds[1], seq1b, len1b) == (ssize_t)len1b);
    close(fds[1]);
    assert(term_find_prompt_fd(&E, fds[0], 0) == 0);
    close(fds[0]);
    assert(E.cy == 2U && E.cx == 4U);
    assert(E.last_match_row == -1);
    assert(E.row[2].hl[4] != HL_MATCH);

    /* Case 2: typing + Backspace narrowing/widening + ESC cancel restores cursor and viewport */
    E.cy = 3U;
    E.cx = 6U;
    E.rowoff = 1U;
    E.coloff = 0U;
    assert(pipe(fds) == 0);
    const char *seq2 = "alphx\x7f\x1b";
    size_t len2 = strlen(seq2);
    assert(write(fds[1], seq2, len2) == (ssize_t)len2);
    close(fds[1]);
    assert(term_find_prompt_fd(&E, fds[0], 0) == 0);
    close(fds[0]);
    assert(E.cy == 3U && E.cx == 6U);
    assert(E.rowoff == 1U && E.coloff == 0U);
    assert(E.last_match_row == -1);
    assert(strcmp(E.statusmsg, "Search canceled") == 0);
    assert(E.row[0].hl[4] != HL_MATCH && E.row[2].hl[4] != HL_MATCH);

    /* Case 3: abrupt pipe EOF / POLLHUP mid-prompt returns -1 and restores cursor cleanly */
    E.cy = 1U;
    E.cx = 2U;
    E.rowoff = 0U;
    E.coloff = 0U;
    assert(pipe(fds) == 0);
    const char *seq3 = "gam";
    size_t len3 = strlen(seq3);
    assert(write(fds[1], seq3, len3) == (ssize_t)len3);
    close(fds[1]);
    assert(term_find_prompt_fd(&E, fds[0], 0) == -1);
    close(fds[0]);
    assert(E.cy == 1U && E.cx == 2U);
    assert(E.rowoff == 0U && E.coloff == 0U);
    assert(E.last_match_row == -1);
    assert(E.row[3].hl[4] != HL_MATCH);

    editor_free(&E);
}

int main(void) {
    test_buffer_edit_split_merge_long_and_utf8();
    test_tabs_and_cx_rx_mapping();
    test_cursor_navigation_and_scrolling();
    test_syntax_highlighting_and_multiline_propagation();
    test_incremental_search_restore_and_tab_cursor();
    test_atomic_io_crlf_errors_and_dirty_quit();
    test_headless_term_key_parser_and_renderer();
    test_interactive_ctrl_f_prompt();
    printf("c-kilo-editor: 8/8 headless test suites passed\n");
    return 0;
}
