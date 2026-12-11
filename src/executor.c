// fork / exec / wait happen here.
//
//   parent (the shell)                 child
//   ------------------                 -----
//   pid = fork()  ------------------>  starts as a copy of the shell
//                                      sets up < > | if needed
//                                      execvp("ls", argv)  -> becomes ls
//   waitpid(pid, &status, 0)           ... ls runs and exits ...
//   reads the exit code from status
//
// With & the parent skips waitpid and goes back to the prompt (see jobs.c).

#include "executor.h"
#include "builtins.h"
#include "events.h"
#include "jobs.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// "grep -i x" from argv, only for showing in jobs / the GUI
static void join_args(char **argv, char *out, size_t len)
{
    out[0] = '\0';
    for (int i = 0; argv[i]; i++) {
        if (i) strncat(out, " ", len - strlen(out) - 1);
        strncat(out, argv[i], len - strlen(out) - 1);
    }
}

static void open_or_die(const char *file, int flags, int target)
{
    int fd = open(file, flags, 0644);
    if (fd < 0) {
        fprintf(stderr, "minishell: %s: %s\n", file, strerror(errno));
        _exit(1);
    }
    dup2(fd, target);
    close(fd);
}

// everything the child does between fork() and exec(). never returns.
static void child(pipeline_t *p, int i, int in_fd, int out_fd, int unused_fd, pid_t group)
{
    command_t *c = &p->cmds[i];

    // the shell ignores Ctrl+C, the program should not
    signal(SIGINT, SIG_DFL);
    signal(SIGQUIT, SIG_DFL);
    signal(SIGCHLD, SIG_DFL);
    sigset_t none;
    sigemptyset(&none);
    sigprocmask(SIG_SETMASK, &none, NULL);

    // background jobs get their own process group, so Ctrl+C in the terminal doesn't hit them
    if (p->background)
        setpgid(0, group);

    // stdin: previous pipe, or nothing for background / GUI (only the shell reads the keyboard)
    if (in_fd != -1) {
        dup2(in_fd, STDIN_FILENO);
        close(in_fd);
    } else if (!c->in_file && (p->background || events_on())) {
        open_or_die("/dev/null", O_RDONLY, STDIN_FILENO);
    }

    // stdout: next pipe
    if (out_fd != -1) {
        dup2(out_fd, STDOUT_FILENO);
        close(out_fd);
    }
    if (unused_fd != -1)
        close(unused_fd);

    // < and > come last so they win over the pipe
    if (c->in_file)
        open_or_die(c->in_file, O_RDONLY, STDIN_FILENO);
    if (c->out_file)
        open_or_die(c->out_file, O_WRONLY | O_CREAT | (c->append ? O_APPEND : O_TRUNC), STDOUT_FILENO);

    // a builtin inside a pipe (e.g. history | grep cd) runs here in the child
    if (is_builtin(c->argv[0])) {
        int r = run_builtin(c->argv);
        fflush(stdout);
        _exit(r);
    }

    execvp(c->argv[0], c->argv);

    // only reached if exec failed
    if (errno == ENOENT) {
        fprintf(stderr, "minishell: %s: command not found\n", c->argv[0]);
        _exit(127);
    }
    fprintf(stderr, "minishell: %s: %s\n", c->argv[0], strerror(errno));
    _exit(126);
}

int run_pipeline(pipeline_t *p, const char *text)
{
    int   n = p->count;
    pid_t pids[MAX_CMDS];
    int   started = 0;
    int   prev_read = -1;            // read end of the pipe from the previous command

    // block SIGCHLD until a background job is in the table,
    // otherwise a very short job could end before we know about it
    sigset_t block, old;
    sigemptyset(&block);
    sigaddset(&block, SIGCHLD);
    sigprocmask(SIG_BLOCK, &block, &old);

    fflush(stdout);                  // or the child would print our buffered text again

    for (int i = 0; i < n; i++) {
        int fd[2] = { -1, -1 };
        if (i < n - 1 && pipe(fd) < 0) {
            perror("minishell: pipe");
            break;
        }

        pid_t pid = fork();
        if (pid < 0) {
            perror("minishell: fork");
            if (fd[0] != -1) { close(fd[0]); close(fd[1]); }
            break;
        }
        if (pid == 0)
            child(p, i, prev_read, fd[1], fd[0], started ? pids[0] : 0);

        // parent
        if (p->background)
            setpgid(pid, started ? pids[0] : pid);
        pids[started++] = pid;
        if (prev_read != -1)
            close(prev_read);
        if (fd[1] != -1)
            close(fd[1]);
        prev_read = fd[0];

        char one[256];
        join_args(p->cmds[i].argv, one, sizeof one);
        ev_send("START %d %s %s", (int)pid, p->background ? "bg" : "fg", one);
    }
    if (prev_read != -1)
        close(prev_read);

    if (started == 0) {
        sigprocmask(SIG_SETMASK, &old, NULL);
        return 1;
    }

    // ---- background: remember it and return to the prompt ----
    if (p->background) {
        int id = jobs_add(pids, started, text);
        ev_send("JOB %d %d", id, (int)pids[started - 1]);
        printf("[%d] %d\n", id, (int)pids[started - 1]);
        fflush(stdout);
        sigprocmask(SIG_SETMASK, &old, NULL);   // a pending SIGCHLD is handled now
        return 0;
    }

    // ---- foreground: wait for every process of the line ----
    sigprocmask(SIG_SETMASK, &old, NULL);
    int code = 0;
    for (int i = 0; i < started; i++) {
        int st;
        while (waitpid(pids[i], &st, 0) < 0 && errno == EINTR)
            ;
        int c = exit_code_of(st);
        ev_send("EXIT %d %d", (int)pids[i], c);
        if (i == started - 1) {
            code = c;
            if (WIFSIGNALED(st))
                fprintf(stderr, "[killed by signal %d: %s]\n", WTERMSIG(st), strsignal(WTERMSIG(st)));
        }
    }
    return code;
}
