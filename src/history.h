#ifndef HISTORY_H
#define HISTORY_H

void        history_add(const char *line);
const char *history_last(void);         // for !!
void        history_print(int n);       // last n lines (0 = all)

#endif
