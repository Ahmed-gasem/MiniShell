#ifndef PARSER_H
#define PARSER_H

#include <stddef.h>

#define MAX_ARGS   64     // words in one command
#define MAX_CMDS   8      // commands in one pipeline (a | b | c ...)
#define MAX_TOKENS 256
#define BUF_SIZE   4096

// one command, e.g.  grep -i main < notes.txt > out.txt
typedef struct {
    char *argv[MAX_ARGS];   // NULL terminated, ready for execvp
    char *in_file;          // after <
    char *out_file;         // after > or >>
    int   append;           // 1 if it was >>
} command_t;

// the whole line, e.g.  ls -l | wc -l &
typedef struct {
    command_t cmds[MAX_CMDS];
    int  count;             // how many commands
    int  background;        // ended with &
    char buf[BUF_SIZE];     // the words live here, argv points into it
} pipeline_t;

// returns 0 = ok, 1 = empty line, -1 = syntax error (message in err)
int parse_line(const char *line, pipeline_t *p, int last_status, char *err, size_t errlen);

#endif
