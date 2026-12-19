#ifndef TINKERVERSE_EDITOR_H
#define TINKERVERSE_EDITOR_H

#include <stddef.h>
#include <termios.h>

#define KILO_TAB_STOP 4
#define KILO_QUIT_TIMES 2

#define HL_HIGHLIGHT_NUMBERS (1U << 0)
#define HL_HIGHLIGHT_STRINGS (1U << 1)

typedef enum {
    HL_NORMAL = 0,
    HL_COMMENT,
    HL_MLCOMMENT,
    HL_KEYWORD1,
    HL_KEYWORD2,
    HL_STRING,
    HL_NUMBER,
    HL_MATCH
} EditorHighlight;

typedef struct {
    const char *filetype;
    const char *const *filematch;
    const char *const *keywords;
    const char *singleline_comment_start;
    const char *multiline_comment_start;
    const char *multiline_comment_end;
    unsigned int flags;
} EditorSyntax;

typedef struct {
    int idx;
    size_t size;
    size_t rsize;
    char *chars;
    char *render;
    unsigned char *hl;
    int hl_open_comment;
} EditorRow;

typedef struct {
    size_t cx;
    size_t cy;
    size_t rx;
    size_t rowoff;
    size_t coloff;
    int screenrows;
    int screencols;
    size_t numrows;
    EditorRow *row;
    int dirty;
    int quit_times;
    int last_match_row;
    char *filename;
    char statusmsg[128];
    const EditorSyntax *syntax;
    int raw_enabled;
    struct termios orig_termios;
} EditorConfig;

typedef enum {
    KEY_BACKSPACE_CODE = 127,
    KEY_ARROW_LEFT = 1000,
    KEY_ARROW_RIGHT,
    KEY_ARROW_UP,
    KEY_ARROW_DOWN,
    KEY_DEL,
    KEY_HOME,
    KEY_END,
    KEY_PAGE_UP,
    KEY_PAGE_DOWN
} EditorKey;

void editor_init(EditorConfig *E);
void editor_free(EditorConfig *E);

void editor_insert_row(EditorConfig *E, size_t at, const char *s, size_t len);
void editor_del_row(EditorConfig *E, size_t at);
void editor_row_insert_char(EditorConfig *E, EditorRow *row, size_t at, int c);
void editor_row_del_char(EditorConfig *E, EditorRow *row, size_t at);

void editor_insert_char(EditorConfig *E, int c);
void editor_insert_newline(EditorConfig *E);
void editor_del_char(EditorConfig *E);
void editor_move_cursor(EditorConfig *E, int key);
void editor_scroll(EditorConfig *E);

int editor_open(EditorConfig *E, const char *filename);
int editor_save(EditorConfig *E);
int editor_request_quit(EditorConfig *E);

int editor_find_next(EditorConfig *E, const char *query, int direction);
void editor_clear_search(EditorConfig *E);
size_t editor_row_cx_to_rx(const EditorRow *row, size_t cx);
size_t editor_row_rx_to_cx(const EditorRow *row, size_t rx);
size_t editor_render_frame(EditorConfig *E, char *out, size_t cap);
void editor_set_status(EditorConfig *E, const char *msg);

void editor_select_syntax_highlight(EditorConfig *E, const char *filename);
void editor_update_syntax(EditorConfig *E, EditorRow *row);
int editor_syntax_to_color(int hl);

int term_enable_raw_mode(EditorConfig *E);
void term_disable_raw_mode(EditorConfig *E);
int term_get_window_size(int *rows, int *cols);
int term_read_key(int fd);
void term_refresh_screen(EditorConfig *E);
int term_find_prompt_fd(EditorConfig *E, int fd, int refresh);
int term_find_prompt(EditorConfig *E);
void term_run_loop(EditorConfig *E);

#endif
