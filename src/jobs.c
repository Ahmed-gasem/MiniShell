// Background jobs (commands that ended with &).
// The shell does not wait for them. When one of them finishes the kernel sends SIGCHLD,
// and on_sigchld() collects it with waitpid(..., WNOHANG) so it does not stay a zombie.

#include "jobs.h"
#include "events.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    int   id;                   // 0 = empty slot
    pid_t pids[MAX_CMDS];       // a finished pid is stored as -pid
    int   npids;
    int   running;              // processes of this job still alive
    int   exit_code;            // of the last command in the job
    int   reported;
    char  cmd[256];
} job_t;

static job_t jobs[MAX_JOBS];

static void block_chld(sigset_t *old)
{
    sigset_t s;
    sigemptyset(&s);
    sigaddset(&s, SIGCHLD);
    sigprocmask(SIG_BLOCK, &s, old);
}
static void restore(sigset_t *old) { sigprocmask(SIG_SETMASK, old, NULL); }

// runs when any child ends. only touches background jobs,
// the foreground command is waited for in executor.c
static void on_sigchld(int sig)
{
    (void)sig;
    int saved = errno;
    for (int j = 0; j < MAX_JOBS; j++) {
        job_t *jb = &jobs[j];
        if (!jb->id || jb->running == 0)
            continue;
        for (int k = 0; k < jb->npids; k++) {
            if (jb->pids[k] <= 0)
                continue;
            int st;
            if (waitpid(jb->pids[k], &st, WNOHANG) == jb->pids[k]) {
                if (k == jb->npids - 1)
                    jb->exit_code = exit_code_of(st);
                jb->pids[k] = -jb->pids[k];
                jb->running--;
            }
        }
        if (jb->running == 0)
            ev_done_safe(jb->id, -jb->pids[jb->npids - 1], jb->exit_code);
    }
    errno = saved;
}

void jobs_init(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_sigchld;
    sa.sa_flags = SA_RESTART;          // so getline() is not cut by the signal
    sigemptyset(&sa.sa_mask);
    sigaction(SIGCHLD, &sa, NULL);
}

int jobs_add(pid_t *pids, int n, const char *cmd)
{
    int next = 1;                      // smallest free job number
    for (int j = 0; j < MAX_JOBS; j++)
        if (jobs[j].id >= next)
            next = jobs[j].id + 1;

    for (int j = 0; j < MAX_JOBS; j++) {
        if (jobs[j].id)
            continue;
        job_t *jb = &jobs[j];
        memset(jb, 0, sizeof *jb);
        jb->id = next;
        jb->npids = n;
        jb->running = n;
        for (int k = 0; k < n; k++)
            jb->pids[k] = pids[k];
        snprintf(jb->cmd, sizeof jb->cmd, "%s", cmd);
        return jb->id;
    }
    return -1;                         // table full, the job still runs but is not tracked
}

void jobs_report_done(int print)
{
    sigset_t old;
    block_chld(&old);
    for (int j = 0; j < MAX_JOBS; j++) {
        job_t *jb = &jobs[j];
        if (jb->id && jb->running == 0 && !jb->reported) {
            if (print)
                printf("[%d]+  Done (exit %d)    %s\n", jb->id, jb->exit_code, jb->cmd);
            jb->id = 0;                // free the slot
        }
    }
    restore(&old);
    fflush(stdout);
}

void jobs_print(void)
{
    sigset_t old;
    int any = 0;
    block_chld(&old);
    for (int j = 0; j < MAX_JOBS; j++) {
        job_t *jb = &jobs[j];
        if (!jb->id)
            continue;
        any = 1;
        pid_t last = jb->pids[jb->npids - 1];
        if (jb->running)
            printf("[%d]  Running          pid %-6d  %s\n", jb->id, (int)last, jb->cmd);
        else
            printf("[%d]  Done (exit %3d)  pid %-6d  %s\n", jb->id, jb->exit_code, (int)-last, jb->cmd);
    }
    restore(&old);
    if (!any)
        printf("no background jobs\n");
    jobs_report_done(0);               // done jobs were just shown, drop them
}

void jobs_wait_all(void)
{
    sigset_t old;
    block_chld(&old);
    for (int j = 0; j < MAX_JOBS; j++) {
        job_t *jb = &jobs[j];
        if (!jb->id || jb->running == 0)
            continue;
        for (int k = 0; k < jb->npids; k++) {
            if (jb->pids[k] <= 0)
                continue;
            int st;
            while (waitpid(jb->pids[k], &st, 0) < 0 && errno == EINTR)
                ;
            if (k == jb->npids - 1)
                jb->exit_code = exit_code_of(st);
            jb->pids[k] = -jb->pids[k];
            jb->running--;
        }
        ev_done_safe(jb->id, -jb->pids[jb->npids - 1], jb->exit_code);
        printf("[%d]+  Done (exit %d)    %s\n", jb->id, jb->exit_code, jb->cmd);
        jb->id = 0;
    }
    restore(&old);
}

int jobs_running(void)
{
    int n = 0;
    for (int j = 0; j < MAX_JOBS; j++)
        if (jobs[j].id && jobs[j].running)
            n++;
    return n;
}
