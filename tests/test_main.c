#define _POSIX_C_SOURCE 200809L

#include "editor.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void test_buffer_edit_split_merge_and_atomic_save(void) {
    EditorConfig E;
    editor_init(&E);

    const char *text = "hello world";
    for (size_t i = 0U; text[i] != '\0'; i++) {
        editor_insert_char(&E, text[i]);
    }
    assert(E.numrows == 1U);
    assert(strcmp(E.row[0].chars, "hello world") == 0);

    E.cx = 5U;
    editor_insert_newline(&E);
    assert(E.numrows == 2U);
    assert(strcmp(E.row[0].chars, "hello") == 0);
    assert(strcmp(E.row[1].chars, " world") == 0);

    /* Backspace at column 0 merges line 1 back onto line 0 */
    E.cy = 1U;
    E.cx = 0U;
    editor_del_char(&E);
    assert(E.numrows == 1U);
    assert(strcmp(E.row[0].chars, "hello world") == 0);
    assert(E.dirty > 0);

    /* Dirty quit confirmation guard */
    assert(editor_request_quit(&E) == 0);

    char path[256];
    snprintf(path, sizeof(path), "/tmp/c_kilo_test_%ld.c", (long)getpid());
    E.filename = strdup(path);
    assert(editor_save(&E) == 0);
    assert(E.dirty == 0);
    assert(editor_request_quit(&E) == 1);
    editor_free(&E);

    EditorConfig E2;
    editor_init(&E2);
    assert(editor_open(&E2, path) == 0);
    assert(E2.numrows == 1U);
    assert(strcmp(E2.row[0].chars, "hello world") == 0);
    editor_free(&E2);
    unlink(path);
}

static void test_c_and_python_syntax_highlighting(void) {
    EditorConfig E;
    editor_init(&E);
    editor_select_syntax_highlight(&E, "demo.c");
    editor_insert_row(&E, 0U, "/* block", 8U);
    editor_insert_row(&E, 1U, "still */ int x = 42; // end", 27U);
    editor_insert_row(&E, 2U, "const char *s = \"ok\";", 21U);

    assert(E.row[0].hl_open_comment == 1);
    assert(E.row[1].hl[0] == HL_MLCOMMENT);
    assert(E.row[1].hl[9] == HL_KEYWORD2);
    assert(E.row[1].hl[17] == HL_NUMBER);
    assert(E.row[1].hl[21] == HL_COMMENT);
    assert(E.row[2].hl[16] == HL_STRING);
    editor_free(&E);

    EditorConfig P;
    editor_init(&P);
    editor_select_syntax_highlight(&P, "app.py");
    editor_insert_row(&P, 0U, "def f(): # hi", 13U);
    assert(P.row[0].hl[0] == HL_KEYWORD1);
    assert(P.row[0].hl[9] == HL_COMMENT);
    editor_free(&P);
}

static void test_incremental_forward_and_reverse_search(void) {
    EditorConfig E;
    editor_init(&E);
    editor_insert_row(&E, 0U, "alpha line", 10U);
    editor_insert_row(&E, 1U, "beta target one", 15U);
    editor_insert_row(&E, 2U, "gamma target two", 16U);

    E.cy = 0U;
    assert(editor_find_next(&E, "target", 1) == 1);
    assert(E.cy == 1U);
    assert(E.row[1].hl[5] == HL_MATCH);

    assert(editor_find_next(&E, "target", 1) == 1);
    assert(E.cy == 2U);

    assert(editor_find_next(&E, "target", -1) == 1);
    assert(E.cy == 1U);

    /* Wrap around backward from row 0 to row 2 */
    E.cy = 0U;
    assert(editor_find_next(&E, "target", -1) == 1);
    assert(E.cy == 2U);

    editor_free(&E);
}

int main(void) {
    test_buffer_edit_split_merge_and_atomic_save();
    test_c_and_python_syntax_highlighting();
    test_incremental_forward_and_reverse_search();
    printf("c-kilo-editor: 3/3 headless test suites passed\n");
    return 0;
}
