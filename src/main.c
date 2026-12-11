// Mini Shell
// Operating Systems project (Ch2 + Ch3): a small command line shell built on fork(), exec() and wait().
//
// main loop:  print prompt -> read a line -> parse it -> builtin? run it here : fork/exec/wait
//
// files:
//   main.c      the loop (this file)
//   parser.c    splits the line into commands, pipes, redirects, &
//   executor.c  fork / exec / wait, pipes and redirects
//   builtins.c  cd, pwd, exit, help, history, jobs, status, wait, clear
//   jobs.c      background jobs + SIGCHLD
//   history.c   the history list
//   events.c    short status lines for the GUI (gui/)

#include "builtins.h"
#include "events.h"
#include "executor.h"
#include "history.h"
#include "jobs.h"
#include "parser.h"

#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int last_status = 0;

static void print_prompt(void)
{
    char cwd[PATH_MAX];
    const char *home = getenv("HOME");
    if (!getcwd(cwd, sizeof cwd))
        strcpy(cwd, "?");

    // show /Users/me/Desktop as ~/Desktop
    const char *shown = cwd;
    char shortp[PATH_MAX];
    if (home && strncmp(cwd, home, strlen(home)) == 0) {
        snprintf(shortp, sizeof shortp, "~%s", cwd + strlen(home));
        shown = shortp;
    }
    // green prompt if the last command worked, red if not
    printf("\033[1;36mminishell\033[0m:\033[1;34m%s\033[0m %s$\033[0m ",
           shown, last_status == 0 ? "\033[1;32m" : "\033[1;31m");
    fflush(stdout);
}

static char *trim(char *s)
{
    while (*s == ' ' || *s == '\t') s++;
    size_t n = strlen(s);
    while (n && (s[n - 1] == '\n' || s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r'))
        s[--n] = '\0';
    return s;
}

int main(void)
{
    events_init();
    jobs_init();
    int gui = events_on();

    // under the GUI stdout is a pipe: flush every line so text shows up right away
    if (gui)
        setvbuf(stdout, NULL, _IOLBF, 0);

    // Ctrl+C should stop the running program, not the shell
    signal(SIGINT, SIG_IGN);
    signal(SIGQUIT, SIG_IGN);

    char cwd[PATH_MAX];
    ev_send("HELLO %d", (int)getpid());
    if (getcwd(cwd, sizeof cwd))
        ev_send("CWD %s", cwd);

    if (!gui)
        printf("Mini Shell - type 'help' for commands, 'exit' to quit\n");

    char  *line = NULL;
    size_t cap = 0;

    while (1) {
        jobs_report_done(!gui);           // the GUI shows finished jobs by itself
        if (gui)
            ev_send("READY %d", last_status);
        else
            print_prompt();

        if (getline(&line, &cap, stdin) < 0) {     // Ctrl+D / GUI closed
            if (!gui) printf("\n");
            break;
        }

        char *cmd = trim(line);
        if (!*cmd)
            continue;

        // !! = run the last command again
        char again[BUF_SIZE];
        if (strcmp(cmd, "!!") == 0) {
            const char *last = history_last();
            if (!last) { fprintf(stderr, "no commands yet\n"); continue; }
            snprintf(again, sizeof again, "%s", last);
            printf("%s\n", again);
            cmd = again;
        }
        history_add(cmd);

        pipeline_t p;
        char err[200];
        int r = parse_line(cmd, &p, last_status, err, sizeof err);
        if (r == 1)
            continue;
        if (r < 0) {
            fprintf(stderr, "minishell: %s\n", err);
            last_status = 2;
            continue;
        }

        // cd / exit / ... alone on the line: run inside the shell itself (no fork)
        if (p.count == 1 && !p.background && is_builtin(p.cmds[0].argv[0])
            && !p.cmds[0].in_file && !p.cmds[0].out_file) {
            last_status = run_builtin(p.cmds[0].argv);
            fflush(stdout);
            ev_send("BUILTIN %s %d", p.cmds[0].argv[0], last_status);
            continue;
        }

        last_status = run_pipeline(&p, cmd);
    }

    free(line);
    return last_status;
}
