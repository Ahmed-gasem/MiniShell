# Mini Shell

Operating Systems project, **Ch2 + Ch3**: a small command-line shell written in C
using `fork()`, `exec()` and `wait()`, with a desktop window (GUI) on top of it.

## Team

| # | Name | ID |
|---|------|----|
| 1 (leader) | Zahra Mohamed Naji Alshaif | 192400847 |
| 2 | Shahad Magdy Abdelhamed | 192400722 |
| 3 | Ahmed Gasem Abdelrahman | 192400548 |
| 4 | Omer Khaled Abdel Aziz | 192400829 |

- Report: [report/Report.pdf](report/Report.pdf)
- Demo video: [demo/MiniShell_demo.mp4](demo/MiniShell_demo.mp4)

## Screenshots

![help and pwd](screenshots/01-help.png)

![processes, background jobs and exit codes](screenshots/02-processes.png)

![commands tab](screenshots/03-commands.png)

## Features

It supports:

- running any program (`ls -l`, `date`, `ps`, ...) with fork / exec / wait
- builtin commands: `cd`, `pwd`, `exit`, `help`, `history`, `jobs`, `status`, `wait`, `clear`
- background jobs with `&` (the shell does not wait, SIGCHLD collects them)
- exit codes: `echo $?`, 127 = command not found, 128 + n = killed by signal n
- pipes `a | b | c`, redirects `> file`, `>> file`, `< file`
- quotes `'a b'` / `"a b"`, `$HOME` style variables, `~`, `!!`

## Run it

```bash
make gui        # build the shell and open the window
make run        # the same shell inside the terminal
make test       # quick checks (14 tests)
```

In VS Code: **Terminal > Run Task > Run Mini Shell (GUI)**, or press **F5**.

Needs: a C compiler (`cc`), `make`, Python 3 with Tkinter (comes with python.org Python on macOS).

## Folders

```
MiniShell/
├── src/                 the shell (C)
│   ├── main.c           main loop: prompt -> read -> parse -> run
│   ├── parser.c/.h      splits a line into commands, |, <, >, >>, &
│   ├── executor.c/.h    fork / exec / wait, pipes and redirects
│   ├── builtins.c/.h    cd, pwd, exit, help, history, jobs, status, wait, clear
│   ├── jobs.c/.h        background jobs + SIGCHLD handler
│   ├── history.c/.h     command history
│   └── events.c/.h      short status lines sent to the GUI
├── gui/                 the window (Python / Tkinter)
│   ├── main.py          start here: builds the shell, opens the window
│   ├── window.py        the window: terminal, process table, history, commands
│   ├── bridge.py        starts build/minishell and talks to it through pipes
│   └── theme.py         colors and fonts
├── tests/run_tests.sh   feeds commands to the shell and checks the output
├── report/              the project report (PDF + Word)
├── demo/                demo video
├── screenshots/         pictures used in this README
├── playground/          the shell starts here (test files go here)
├── build/               compiled files (make creates it)
└── Makefile
```

## How it works

### One command

```
shell                                child
-----                                -----
pid = fork()   --------------------> a copy of the shell
                                     dup2() for < > |   (if any)
                                     execvp("ls", argv) -> now it IS ls
waitpid(pid, &status, 0)             ... runs, then exit(0)
exit code = WEXITSTATUS(status)
```

- `cd` and `exit` are builtins on purpose: a child process can't change the
  parent's folder or close it, so the shell runs them itself without `fork()`.
- If `execvp()` fails the child prints `command not found` and exits with 127.
- If a program is killed (Stop button, `kill`), the code is 128 + signal number
  (SIGINT = 130, SIGKILL = 137, SIGTERM = 143), same as bash.

### Background (`&`)

The shell forks but does not call `waitpid()`, it goes straight back to the prompt.
When the job ends the kernel sends **SIGCHLD**; the handler in `jobs.c` calls
`waitpid(pid, &st, WNOHANG)` so the process does not stay a zombie, and the shell
prints `[1]+ Done (exit 0)`. SIGCHLD is blocked while a job is being added to the
table, so even a very short job is never missed.

### Pipes

For `ls | wc -l` the shell makes a `pipe()`, forks twice, and connects
`ls` stdout -> pipe -> `wc` stdin with `dup2()`. Then it waits for both.

### The GUI

The window does **not** run commands itself. `bridge.py` starts the real
`build/minishell` as a child process and connects 3 pipes:

| pipe      | what goes through it                                         |
|-----------|--------------------------------------------------------------|
| stdin     | the commands you type                                        |
| stdout/err| the output, shown in the terminal area (errors in red)       |
| events    | `START pid fg ls`, `EXIT pid 0`, `DONE job pid code`, `CWD`, `READY` |

The events fill the **Processes** table (PID, command, FG/BG, state, exit code).
**Stop** sends SIGINT to the running program (like Ctrl+C),
**Kill selected** sends SIGTERM to a background process.

## Things to try (demo)

```
pwd
ls -l
sleep 3              # the window waits, Stop works here
sleep 20 &           # returns at once, see it in Processes, then Kill selected
jobs
nosuchcmd            # exit 127
echo $?
ls | wc -l
echo hello > a.txt
cat < a.txt
cd ..
history
exit 5               # the shell closes with code 5, then Restart shell
```
