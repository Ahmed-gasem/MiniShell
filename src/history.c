#include "history.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HIST_MAX 100

static char *lines[HIST_MAX];
static int   count = 0;          // total lines ever added (numbers keep going up)

void history_add(const char *line)
{
    int slot = count % HIST_MAX;
    free(lines[slot]);
    lines[slot] = strdup(line);
    count++;
}

const char *history_last(void)
{
    return count ? lines[(count - 1) % HIST_MAX] : NULL;
}

void history_print(int n)
{
    int first = count > HIST_MAX ? count - HIST_MAX : 0;
    if (n > 0 && count - n > first)
        first = count - n;
    for (int i = first; i < count; i++)
        printf("%5d  %s\n", i + 1, lines[i % HIST_MAX]);
}
