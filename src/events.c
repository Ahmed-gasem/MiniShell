#include "events.h"

#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int ev_fd = -1;

void events_init(void)
{
    const char *s = getenv("MINISHELL_EVENT_FD");
    if (!s)
        return;
    ev_fd = atoi(s);
    if (fcntl(ev_fd, F_GETFD) == -1) {      // not a real fd, ignore it
        ev_fd = -1;
        return;
    }
    // programs we exec must not keep this pipe open
    fcntl(ev_fd, F_SETFD, FD_CLOEXEC);
}

int events_on(void) { return ev_fd >= 0; }

void ev_send(const char *fmt, ...)
{
    if (ev_fd < 0)
        return;
    char b[1200];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(b, sizeof b - 1, fmt, ap);
    va_end(ap);
    if (n < 0)
        return;
    if (n > (int)sizeof b - 2)
        n = sizeof b - 2;
    b[n++] = '\n';
    write(ev_fd, b, n);
}

// printf is not allowed inside a signal handler, so numbers are written by hand here
static int put_num(char *dst, int v)
{
    char tmp[16];
    int n = 0, len = 0;
    if (v < 0) { dst[len++] = '-'; v = -v; }
    do { tmp[n++] = '0' + v % 10; v /= 10; } while (v);
    while (n) dst[len++] = tmp[--n];
    return len;
}

void ev_done_safe(int job, int pid, int code)
{
    if (ev_fd < 0)
        return;
    char b[64];
    int n = 0;
    memcpy(b, "DONE ", 5); n = 5;
    n += put_num(b + n, job);  b[n++] = ' ';
    n += put_num(b + n, pid);  b[n++] = ' ';
    n += put_num(b + n, code); b[n++] = '\n';
    write(ev_fd, b, n);
}
