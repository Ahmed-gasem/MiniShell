#ifndef EXECUTOR_H
#define EXECUTOR_H

#include "parser.h"

// runs a parsed line with fork() + exec() + wait().
// returns the exit code of the last command (0 right away for background jobs)
int run_pipeline(pipeline_t *p, const char *text);

#endif
