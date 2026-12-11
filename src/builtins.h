#ifndef BUILTINS_H
#define BUILTINS_H

// commands the shell runs itself, without fork/exec.
// cd and exit HAVE to be builtins: a child process can't change the parent's folder or end it.

extern int last_status;                 // exit code of the last command (main.c)

int is_builtin(const char *name);
int run_builtin(char **argv);           // returns the exit code

#endif
