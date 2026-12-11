#include "parser.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// copy a word into p->buf and return where it landed
static char *store(pipeline_t *p, size_t *used, const char *s)
{
    size_t n = strlen(s) + 1;
    if (*used + n > sizeof p->buf)
        return NULL;
    char *dst = p->buf + *used;
    memcpy(dst, s, n);
    *used += n;
    return dst;
}

static int fail(char *err, size_t errlen, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
    return -1;
}

static int is_op_char(char c) { return c == '|' || c == '&' || c == '<' || c == '>'; }

// small helpers to build one word in a fixed buffer (1024 chars is plenty here)
static void add_char(char *out, size_t *wl, char c)
{
    if (*wl < 1023) out[(*wl)++] = c;
}
static void add_str(char *out, size_t *wl, const char *str)
{
    while (*str) add_char(out, wl, *str++);
}

// s points at '$'. writes the value and returns where reading continues
static const char *expand_var(const char *s, char *out, size_t *wl, int last_status)
{
    s++;                                        // skip $
    if (*s == '?') {                            // $? = last exit code
        char num[16];
        snprintf(num, sizeof num, "%d", last_status);
        add_str(out, wl, num);
        return s + 1;
    }
    if (!(isalpha((unsigned char)*s) || *s == '_')) {   // a lonely $ stays as it is
        add_char(out, wl, '$');
        return s;
    }
    char name[128];
    size_t n = 0;
    while ((isalnum((unsigned char)*s) || *s == '_') && n < sizeof name - 1)
        name[n++] = *s++;
    name[n] = '\0';
    const char *val = getenv(name);
    if (val) add_str(out, wl, val);
    return s;
}

int parse_line(const char *line, pipeline_t *p, int last_status, char *err, size_t errlen)
{
    char *tok[MAX_TOKENS];
    int   op[MAX_TOKENS];       // 1 if the token is an operator
    int   nt = 0;
    size_t used = 0;
    const char *s = line;

    memset(p, 0, sizeof *p);

    // step 1: split the line into words and operators
    while (*s) {
        if (isspace((unsigned char)*s)) { s++; continue; }
        if (nt >= MAX_TOKENS - 1)
            return fail(err, errlen, "too many words");

        if (is_op_char(*s)) {
            char o[3] = { *s, 0, 0 };
            if (s[0] == '>' && s[1] == '>') { o[1] = '>'; s++; }
            s++;
            tok[nt] = store(p, &used, o);
            op[nt++] = 1;
            continue;
        }

        // a normal word. 'single' and "double" quotes keep spaces together,
        // $? and $NAME are replaced (but not inside 'single quotes')
        char out[1024];
        size_t wl = 0;
        int start = 1;                          // still at the first char of the word (for ~)
        while (*s && !isspace((unsigned char)*s) && !is_op_char(*s)) {
            if (*s == '\'') {
                s++;
                while (*s && *s != '\'') add_char(out, &wl, *s++);
                if (!*s) return fail(err, errlen, "missing closing quote '");
                s++;
            } else if (*s == '"') {
                s++;
                while (*s && *s != '"') {
                    if (*s == '$') s = expand_var(s, out, &wl, last_status);
                    else add_char(out, &wl, *s++);
                }
                if (!*s) return fail(err, errlen, "missing closing quote \"");
                s++;
            } else if (*s == '\\' && s[1]) {
                add_char(out, &wl, s[1]);
                s += 2;
            } else if (*s == '$') {
                s = expand_var(s, out, &wl, last_status);
            } else if (*s == '~' && start && (s[1] == '\0' || s[1] == '/' || isspace((unsigned char)s[1]))) {
                const char *home = getenv("HOME");
                add_str(out, &wl, home ? home : "~");
                s++;
            } else {
                add_char(out, &wl, *s++);
            }
            start = 0;
        }
        out[wl] = '\0';

        tok[nt] = store(p, &used, out);
        if (!tok[nt])
            return fail(err, errlen, "line is too long");
        op[nt++] = 0;
    }

    if (nt == 0)
        return 1;

    // step 2: group the words into commands
    command_t *c = &p->cmds[0];
    int argc = 0;
    p->count = 1;

    for (int i = 0; i < nt; i++) {
        if (!op[i]) {
            if (argc >= MAX_ARGS - 1)
                return fail(err, errlen, "too many arguments");
            c->argv[argc++] = tok[i];
            continue;
        }

        const char *o = tok[i];
        if (strcmp(o, "|") == 0) {
            if (argc == 0)
                return fail(err, errlen, "missing command before |");
            if (p->count >= MAX_CMDS)
                return fail(err, errlen, "too many pipes (max %d commands)", MAX_CMDS);
            c->argv[argc] = NULL;
            c = &p->cmds[p->count++];
            argc = 0;
        } else if (strcmp(o, "&") == 0) {
            if (i != nt - 1)
                return fail(err, errlen, "& can only be at the end of the line");
            p->background = 1;
        } else {                               // < > >>
            if (i + 1 >= nt || op[i + 1])
                return fail(err, errlen, "missing file name after %s", o);
            char *file = tok[++i];
            if (o[0] == '<') {
                c->in_file = file;
            } else {
                c->out_file = file;
                c->append = (o[1] == '>');
            }
        }
    }

    if (argc == 0)
        return fail(err, errlen, p->count > 1 ? "missing command after |" : "missing command");
    c->argv[argc] = NULL;
    return 0;
}
