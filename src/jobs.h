#ifndef JOBS_H
#define JOBS_H

#include <sys/types.h>
#include <sys/wait.h>
#include "parser.h"

#define MAX_JOBS 32

// exit code the way bash shows it: normal exit -> its code, killed by a signal -> 128 + signal
static inline int exit_code_of(int st)
{
    if (WIFEXITED(st))   return WEXITSTATUS(st);
    if (WIFSIGNALED(st)) return 128 + WTERMSIG(st);
    return 1;
}

void jobs_init(void);                                   // installs the SIGCHLD handler
int  jobs_add(pid_t *pids, int n, const char *cmd);     // call with SIGCHLD blocked, returns job id
void jobs_print(void);                                  // the "jobs" command
void jobs_report_done(int print);                       // "[1]+ Done ..." before the next prompt
void jobs_wait_all(void);                               // the "wait" command
int  jobs_running(void);

#endif
