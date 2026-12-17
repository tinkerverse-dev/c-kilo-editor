#include "editor.h"

#include <stdio.h>

int main(int argc, char **argv) {
    EditorConfig E;
    editor_init(&E);
    if (argc >= 2) {
        (void)editor_open(&E, argv[1]);
    }
    editor_set_status(&E, "HELP: Ctrl-S = save | Ctrl-Q = quit");
    term_run_loop(&E);
    editor_free(&E);
    return 0;
}
