#ifndef EVENTS_H
#define EVENTS_H

// Messages for the GUI.
// The GUI starts the shell with MINISHELL_EVENT_FD=<fd>. If that is set, the shell
// writes one short line per event to that fd (process started, process ended, ...).
// When the shell runs in a normal terminal this file does nothing.

void events_init(void);
int  events_on(void);                       // 1 = running under the GUI
void ev_send(const char *fmt, ...);         // one line, \n added
void ev_done_safe(int job, int pid, int code);   // safe to call from a signal handler

#endif
