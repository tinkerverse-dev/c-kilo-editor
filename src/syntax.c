#include "editor.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static const char *const C_EXTS[] = {".c", ".h", ".cpp", NULL};
static const char *const C_KEYWORDS[] = {
    "switch", "if", "while", "for", "break", "continue", "return", "else",
    "struct", "union", "typedef", "static", "enum", "case", "default",
    "int|", "long|", "double|", "float|", "char|", "unsigned|", "signed|",
    "void|", "size_t|", "uint8_t|", NULL
};

static const char *const PY_EXTS[] = {".py", NULL};
static const char *const PY_KEYWORDS[] = {
    "def", "return", "if", "elif", "else", "for", "while", "break",
    "continue", "import", "from", "as", "class", "pass", "try", "except",
    "int|", "str|", "list|", "dict|", "bool|", "None|", "True|", "False|", NULL
};

static const EditorSyntax HLDB[] = {
    {
        "c",
        C_EXTS,
        C_KEYWORDS,
        "//",
        "/*",
        "*/",
        HL_HIGHLIGHT_NUMBERS | HL_HIGHLIGHT_STRINGS,
    },
    {
        "python",
        PY_EXTS,
        PY_KEYWORDS,
        "#",
        NULL,
        NULL,
        HL_HIGHLIGHT_NUMBERS | HL_HIGHLIGHT_STRINGS,
    },
};

static int is_separator(int c) {
    return isspace((unsigned char)c) || c == '\0' || strchr(",.()+-/*=~%<>[];{}", c) != NULL;
}

void editor_update_syntax(EditorConfig *E, EditorRow *row) {
    unsigned char *grown = (unsigned char *)realloc(row->hl, row->rsize > 0U ? row->rsize : 1U);
    if (grown == NULL) {
        return;
    }
    row->hl = grown;
    if (row->rsize > 0U) {
        memset(row->hl, HL_NORMAL, row->rsize);
    }

    if (E->syntax == NULL) {
        row->hl_open_comment = 0;
        return;
    }

    const char *const *keywords = E->syntax->keywords;
    const char *scs = E->syntax->singleline_comment_start;
    const char *mcs = E->syntax->multiline_comment_start;
    const char *mce = E->syntax->multiline_comment_end;

    size_t scs_len = (scs != NULL) ? strlen(scs) : 0U;
    size_t mcs_len = (mcs != NULL) ? strlen(mcs) : 0U;
    size_t mce_len = (mce != NULL) ? strlen(mce) : 0U;

    int prev_sep = 1;
    int in_string = 0;
    int in_comment = (row->idx > 0 && E->row[row->idx - 1].hl_open_comment);

    size_t i = 0U;
    while (i < row->rsize) {
        char c = row->render[i];
        unsigned char prev_hl = (i > 0U) ? row->hl[i - 1U] : (unsigned char)HL_NORMAL;

        if (scs_len > 0U && !in_string && !in_comment) {
            if (i + scs_len <= row->rsize && strncmp(&row->render[i], scs, scs_len) == 0) {
                memset(&row->hl[i], HL_COMMENT, row->rsize - i);
                break;
            }
        }

        if (mcs_len > 0U && mce_len > 0U && !in_string) {
            if (in_comment) {
                row->hl[i] = HL_MLCOMMENT;
                if (i + mce_len <= row->rsize && strncmp(&row->render[i], mce, mce_len) == 0) {
                    memset(&row->hl[i], HL_MLCOMMENT, mce_len);
                    i += mce_len;
                    in_comment = 0;
                    prev_sep = 1;
                    continue;
                }
                i++;
                continue;
            } else if (i + mcs_len <= row->rsize && strncmp(&row->render[i], mcs, mcs_len) == 0) {
                memset(&row->hl[i], HL_MLCOMMENT, mcs_len);
                i += mcs_len;
                in_comment = 1;
                continue;
            }
        }

        if ((E->syntax->flags & HL_HIGHLIGHT_STRINGS) != 0U) {
            if (in_string != 0) {
                row->hl[i] = HL_STRING;
                if (c == '\\' && i + 1U < row->rsize) {
                    row->hl[i + 1U] = HL_STRING;
                    i += 2U;
                    continue;
                }
                if (c == in_string) {
                    in_string = 0;
                }
                i++;
                prev_sep = 1;
                continue;
            } else if (c == '"' || c == '\'') {
                in_string = c;
                row->hl[i] = HL_STRING;
                i++;
                continue;
            }
        }

        if ((E->syntax->flags & HL_HIGHLIGHT_NUMBERS) != 0U) {
            if ((isdigit((unsigned char)c) && (prev_sep || prev_hl == HL_NUMBER))
                || (c == '.' && prev_hl == HL_NUMBER)) {
                row->hl[i] = HL_NUMBER;
                i++;
                prev_sep = 0;
                continue;
            }
        }

        if (prev_sep) {
            size_t j = 0U;
            while (keywords[j] != NULL) {
                const char *kw = keywords[j];
                size_t klen = strlen(kw);
                int kw2 = (klen > 0U && kw[klen - 1U] == '|');
                if (kw2) {
                    klen--;
                }
                if (i + klen <= row->rsize && strncmp(&row->render[i], kw, klen) == 0
                    && is_separator(row->render[i + klen])) {
                    memset(&row->hl[i], kw2 ? HL_KEYWORD2 : HL_KEYWORD1, klen);
                    i += klen;
                    break;
                }
                j++;
            }
            if (keywords[j] != NULL) {
                prev_sep = 0;
                continue;
            }
        }

        prev_sep = is_separator(c);
        i++;
    }

    int changed = (row->hl_open_comment != in_comment);
    row->hl_open_comment = in_comment;
    if (changed && (size_t)(row->idx + 1) < E->numrows) {
        editor_update_syntax(E, &E->row[row->idx + 1]);
    }
}

int editor_syntax_to_color(int hl) {
    switch (hl) {
        case HL_COMMENT:
        case HL_MLCOMMENT:
            return 36;
        case HL_KEYWORD1:
            return 33;
        case HL_KEYWORD2:
            return 32;
        case HL_STRING:
            return 35;
        case HL_NUMBER:
            return 31;
        case HL_MATCH:
            return 34;
        default:
            return 37;
    }
}

void editor_select_syntax_highlight(EditorConfig *E, const char *filename) {
    E->syntax = NULL;
    if (filename != NULL) {
        const char *ext = strrchr(filename, '.');
        size_t entries = sizeof(HLDB) / sizeof(HLDB[0]);
        for (size_t j = 0U; j < entries; j++) {
            const EditorSyntax *s = &HLDB[j];
            for (size_t i = 0U; s->filematch[i] != NULL; i++) {
                int is_ext = (s->filematch[i][0] == '.');
                if ((is_ext && ext != NULL && strcmp(ext, s->filematch[i]) == 0)
                    || (!is_ext && strstr(filename, s->filematch[i]) != NULL)) {
                    E->syntax = s;
                    break;
                }
            }
            if (E->syntax != NULL) {
                break;
            }
        }
    }
    for (size_t r = 0U; r < E->numrows; r++) {
        editor_update_syntax(E, &E->row[r]);
    }
}
