#include "builtins.h"
#include "events.h"
#include "history.h"
#include "jobs.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int b_cd(char **argv);
static int b_pwd(char **argv);
static int b_exit(char **argv);
static int b_help(char **argv);
static int b_history(char **argv);
static int b_jobs(char **argv);
static int b_status(char **argv);
static int b_wait(char **argv);
static int b_clear(char **argv);

typedef struct {
    const char *name;
    int (*fn)(char **argv);
    const char *usage;
} builtin_t;

static const builtin_t table[] = {
    { "cd",      b_cd,      "cd [folder]      change folder (no folder = home, - = previous)" },
    { "pwd",     b_pwd,     "pwd              print the current folder" },
    { "exit",    b_exit,    "exit [code]      close the shell" },
    { "help",    b_help,    "help             this list" },
    { "history", b_history, "history [n]      last commands (!! runs the last one again)" },
    { "jobs",    b_jobs,    "jobs             background jobs and their state" },
    { "status",  b_status,  "status           exit code of the last command (same as echo $?)" },
    { "wait",    b_wait,    "wait             wait until all background jobs finish" },
    { "clear",   b_clear,   "clear            clear the screen" },
    { NULL, NULL, NULL }
};

int is_builtin(const char *name)
{
    for (int i = 0; table[i].name; i++)
        if (strcmp(name, table[i].name) == 0)
            return 1;
    return 0;
}

int run_builtin(char **argv)
{
    for (int i = 0; table[i].name; i++)
        if (strcmp(argv[0], table[i].name) == 0)
            return table[i].fn(argv);
    return 1;
}

// ---- the builtins ----

static int b_cd(char **argv)
{
    const char *dir = argv[1];
    if (!dir)
        dir = getenv("HOME");
    else if (strcmp(dir, "-") == 0) {
        dir = getenv("OLDPWD");
        if (!dir) { fprintf(stderr, "cd: no previous folder\n"); return 1; }
        printf("%s\n", dir);
    }

    char before[PATH_MAX];
    if (!getcwd(before, sizeof before))
        before[0] = '\0';

    if (chdir(dir) != 0) {
        fprintf(stderr, "cd: %s: %s\n", dir, strerror(errno));
        return 1;
    }

    char now[PATH_MAX];
    if (getcwd(now, sizeof now)) {
        setenv("OLDPWD", before, 1);
        setenv("PWD", now, 1);
        ev_send("CWD %s", now);
    }
    return 0;
}

static int b_pwd(char **argv)
{
    (void)argv;
    char now[PATH_MAX];
    if (!getcwd(now, sizeof now)) { perror("pwd"); return 1; }
    printf("%s\n", now);
    return 0;
}

static int b_exit(char **argv)
{
    int code = argv[1] ? atoi(argv[1]) : last_status;
    if (jobs_running())
        printf("note: %d background job(s) still running\n", jobs_running());
    fflush(stdout);
    exit(code & 0xff);
}

static int b_help(char **argv)
{
    (void)argv;
    printf("Mini Shell - builtin commands:\n");
    for (int i = 0; table[i].name; i++)
        printf("  %s\n", table[i].usage);
    printf("\nAnything else is run as a program with fork() + exec() + wait().\n");
    printf("  cmd &            run in the background\n");
    printf("  cmd > file       write output to a file (>> adds to the end)\n");
    printf("  cmd < file       read input from a file\n");
    printf("  cmd1 | cmd2      pipe: output of cmd1 goes into cmd2\n");
    printf("  echo $?          exit code of the last command\n");
    return 0;
}

static int b_history(char **argv)
{
    history_print(argv[1] ? atoi(argv[1]) : 0);
    return 0;
}

static int b_jobs(char **argv)   { (void)argv; jobs_print(); return 0; }
static int b_status(char **argv) { (void)argv; printf("%d\n", last_status); return 0; }
static int b_wait(char **argv)   { (void)argv; jobs_wait_all(); return 0; }

static int b_clear(char **argv)
{
    (void)argv;
    printf("\033[H\033[2J");
    return 0;
}
