# The main window.
#
#  +------------------------------------------------------------+
#  | Mini Shell                               shell pid | restart|   header
#  +--------------------------------------+---------------------+
#  | output of the shell                  | Processes | History |
#  |                                      | Commands            |   body
#  | [quick buttons]                      |                     |
#  | ~/folder $ [ type here ]  Run  Stop  |                     |
#  +--------------------------------------+---------------------+
#  | last exit code | background jobs | foreground            |   status bar
#  +------------------------------------------------------------+

import os
import re
import signal
import time
import tkinter as tk
from tkinter import ttk

import theme as T
from bridge import ShellBridge

ANSI = re.compile(r"\x1b\[[0-9;?]*[A-Za-z]")       # color codes some programs print

QUICK = ["ls -l", "pwd", "date", "sleep 3", "sleep 20 &", "jobs",
         "ls | wc -l", "echo hi > a.txt", "cat < a.txt", "nosuchcmd", "history", "help"]

COMMANDS = [
    ("Builtins (run inside the shell, no fork)", None),
    ("cd folder", "change folder (cd .. / cd ~ / cd -)"),
    ("pwd", "current folder"),
    ("exit [code]", "close the shell"),
    ("history", "last commands, !! runs the last one"),
    ("jobs", "background jobs"),
    ("wait", "wait for all background jobs"),
    ("status", "exit code of the last command"),
    ("help", "help inside the shell"),
    ("clear", "clear the screen"),
    ("Programs (fork + exec + wait)", None),
    ("ls -l", "list files"),
    ("date", "today's date"),
    ("sleep 3", "foreground: the shell waits 3 s"),
    ("sleep 10 &", "background: the shell does not wait"),
    ("echo $?", "exit code of the last command"),
    ("false", "a program that exits with 1"),
    ("nosuchcmd", "exec fails -> exit code 127"),
    ("Pipes and redirects", None),
    ("ls | wc -l", "pipe: ls output goes into wc"),
    ("ps | grep minishell", "find the shell process"),
    ("echo hi > a.txt", "write to a file"),
    ("echo more >> a.txt", "add to the end of a file"),
    ("cat < a.txt", "read from a file"),
]


class MiniShellApp(tk.Tk):
    def __init__(self, binary, start_dir):
        super().__init__()
        self.binary = binary
        self.start_dir = start_dir
        self.title("Mini Shell")
        self.geometry("1180x740")
        self.minsize(900, 560)
        self.configure(bg=T.BG)

        self.cwd = start_dir
        self.shell_pid = None
        self.fg_pids = set()        # foreground processes running now
        self.pending_bg = []        # bg pids started, waiting for their job number
        self.pid_job = {}           # pid -> job number
        self.waiting = False        # a command was sent and the shell is busy
        self.sent_at = 0.0
        self.hist = []              # what was typed, for the arrow keys
        self.hist_pos = 0

        self._style()
        self._build()
        self._start_shell()
        self.protocol("WM_DELETE_WINDOW", self._on_close)
        self.after(30, self._poll)

    # ------------------------------------------------------------ layout

    def _style(self):
        s = ttk.Style(self)
        s.theme_use("clam")
        s.configure(".", background=T.BG, foreground=T.TEXT, fieldbackground=T.FIELD,
                    bordercolor=T.LINE, font=T.UI)
        s.configure("TFrame", background=T.BG)
        s.configure("Panel.TFrame", background=T.PANEL)
        s.configure("TLabel", background=T.BG, foreground=T.TEXT)
        s.configure("Panel.TLabel", background=T.PANEL, foreground=T.TEXT)
        s.configure("Muted.TLabel", background=T.PANEL, foreground=T.MUTED, font=T.SMALL)
        s.configure("TButton", background=T.PANEL, foreground=T.TEXT, bordercolor=T.LINE,
                    focusthickness=0, padding=(10, 5))
        s.map("TButton", background=[("active", T.LINE), ("disabled", T.BG)],
              foreground=[("disabled", T.MUTED)])
        s.configure("Accent.TButton", background=T.ACCENT, foreground="#0b0d12", font=(T.UI[0], T.UI[1], "bold"))
        s.map("Accent.TButton", background=[("active", "#7cc8ff"), ("disabled", T.LINE)])
        s.configure("Stop.TButton", background="#5a2430", foreground="#ffd6d6")
        s.map("Stop.TButton", background=[("active", "#7a2f3e"), ("disabled", T.BG)])
        s.configure("Quick.TButton", padding=(8, 3), font=T.SMALL)
        s.configure("TNotebook", background=T.PANEL, borderwidth=0)
        s.configure("TNotebook.Tab", background=T.BG, foreground=T.MUTED, padding=(14, 6))
        s.map("TNotebook.Tab", background=[("selected", T.PANEL)], foreground=[("selected", T.TEXT)])
        s.configure("Treeview", background=T.FIELD, fieldbackground=T.FIELD, foreground=T.TEXT,
                    rowheight=26, borderwidth=0, font=T.MONO)
        s.configure("Treeview.Heading", background=T.PANEL, foreground=T.MUTED, relief="flat")
        s.map("Treeview", background=[("selected", "#2a3550")])
        s.configure("TEntry", fieldbackground=T.FIELD, foreground=T.TEXT, insertcolor=T.TEXT, padding=6)

    def _build(self):
        # header
        top = ttk.Frame(self, style="Panel.TFrame", padding=(16, 10))
        top.pack(fill="x")
        ttk.Label(top, text="Mini Shell", font=T.TITLE, style="Panel.TLabel").pack(side="left")
        ttk.Label(top, text="   fork()  ·  exec()  ·  wait()   |   Operating Systems project",
                  style="Muted.TLabel").pack(side="left", pady=(6, 0))
        self.restart_btn = ttk.Button(top, text="Restart shell", command=self._restart)
        self.restart_btn.pack(side="right")
        self.pid_lbl = ttk.Label(top, text="starting…", style="Muted.TLabel")
        self.pid_lbl.pack(side="right", padx=12)

        # status bar (packed before the body so it stays at the bottom)
        bar = ttk.Frame(self, style="Panel.TFrame", padding=(16, 6))
        bar.pack(fill="x", side="bottom")
        self.code_lbl = tk.Label(bar, text="last exit code: -", bg=T.PANEL, fg=T.MUTED, font=T.MONO_BOLD)
        self.code_lbl.pack(side="left")
        self.bg_lbl = ttk.Label(bar, text="background jobs: 0", style="Muted.TLabel")
        self.bg_lbl.pack(side="left", padx=24)
        self.fg_lbl = ttk.Label(bar, text="idle", style="Muted.TLabel")
        self.fg_lbl.pack(side="right")

        body = ttk.PanedWindow(self, orient="horizontal")
        body.pack(fill="both", expand=True)
        self.after(150, lambda: body.sashpos(0, max(560, self.winfo_width() - 460)))   # side panel ~460px

        # left: terminal
        left = ttk.Frame(body, padding=(12, 12, 6, 10))
        body.add(left, weight=3)

        out_box = tk.Frame(left, bg=T.LINE, bd=0)
        out_box.pack(fill="both", expand=True)
        self.out = tk.Text(out_box, bg=T.FIELD, fg=T.TEXT, insertbackground=T.TEXT, font=T.MONO,
                           wrap="char", bd=0, padx=12, pady=10, highlightthickness=0, state="disabled")
        sb = ttk.Scrollbar(out_box, command=self.out.yview)
        self.out.configure(yscrollcommand=sb.set)
        sb.pack(side="right", fill="y")
        self.out.pack(side="left", fill="both", expand=True, padx=1, pady=1)
        self.out.tag_configure("cmd", foreground=T.ACCENT, font=T.MONO_BOLD)
        self.out.tag_configure("prompt", foreground=T.PURPLE)
        self.out.tag_configure("err", foreground=T.RED)
        self.out.tag_configure("info", foreground=T.MUTED)
        self.out.tag_configure("ok", foreground=T.GREEN)
        self.out.tag_configure("bad", foreground=T.RED)
        self.out.tag_configure("job", foreground=T.YELLOW)

        # quick buttons, 6 per row
        quick = ttk.Frame(left)
        quick.pack(fill="x", pady=(8, 0))
        ttk.Label(quick, text="try:", foreground=T.MUTED).grid(row=0, column=0, padx=(0, 6), sticky="w")
        for i, q in enumerate(QUICK):
            ttk.Button(quick, text=q, style="Quick.TButton",
                       command=lambda c=q: self._run(c)).grid(row=i // 6, column=1 + i % 6, padx=2, pady=2, sticky="ew")
        for c in range(1, 7):
            quick.columnconfigure(c, weight=1)

        row = ttk.Frame(left)
        row.pack(fill="x", pady=(8, 0))
        self.prompt_lbl = tk.Label(row, text="~ $", bg=T.BG, fg=T.PURPLE, font=T.MONO_BOLD)
        self.prompt_lbl.pack(side="left", padx=(0, 8))
        self.entry = ttk.Entry(row, font=T.MONO)
        self.entry.pack(side="left", fill="x", expand=True)
        self.entry.bind("<Return>", lambda e: self._run(self.entry.get()))
        self.entry.bind("<Up>", lambda e: self._hist_move(-1))
        self.entry.bind("<Down>", lambda e: self._hist_move(1))
        self.entry.bind("<Control-c>", lambda e: self._stop())
        self.entry.bind("<Control-l>", lambda e: self._clear())
        self.run_btn = ttk.Button(row, text="Run ⏎", style="Accent.TButton",
                                  command=lambda: self._run(self.entry.get()))
        self.run_btn.pack(side="left", padx=(8, 4))
        self.stop_btn = ttk.Button(row, text="Stop (Ctrl+C)", style="Stop.TButton",
                                   command=self._stop, state="disabled")
        self.stop_btn.pack(side="left")
        self.entry.focus_set()

        # right: tabs
        right = ttk.Frame(body, style="Panel.TFrame", padding=(6, 12, 12, 10))
        body.add(right, weight=2)
        tabs = ttk.Notebook(right)
        tabs.pack(fill="both", expand=True)

        # tab 1: processes
        ptab = ttk.Frame(tabs, style="Panel.TFrame", padding=8)
        tabs.add(ptab, text="Processes")
        cols = ("pid", "cmd", "type", "state", "code")
        self.procs = ttk.Treeview(ptab, columns=cols, show="headings", selectmode="browse")
        for c, label, w, anchor in (("pid", "PID", 64, "center"), ("cmd", "Command", 150, "w"),
                                    ("type", "Type", 48, "center"), ("state", "State", 120, "center"),
                                    ("code", "Exit", 44, "center")):
            self.procs.heading(c, text=label)
            self.procs.column(c, width=w, anchor=anchor, stretch=(c == "cmd"))
        self.procs.tag_configure("running", foreground=T.YELLOW)
        self.procs.tag_configure("ok", foreground=T.GREEN)
        self.procs.tag_configure("bad", foreground=T.RED)
        self.procs.pack(fill="both", expand=True)
        pbtn = ttk.Frame(ptab, style="Panel.TFrame")
        pbtn.pack(fill="x", pady=(8, 0))
        ttk.Button(pbtn, text="Kill selected (SIGTERM)", command=self._kill_selected).pack(side="left")
        ttk.Button(pbtn, text="Clear finished", command=self._clear_finished).pack(side="left", padx=6)
        ttk.Label(ptab, text="Every row is a real child process made with fork().\n"
                            "FG = the shell waited for it, BG = started with &.",
                  style="Muted.TLabel", justify="left").pack(anchor="w", pady=(8, 0))

        # tab 2: history
        htab = ttk.Frame(tabs, style="Panel.TFrame", padding=8)
        tabs.add(htab, text="History")
        self.hist_list = tk.Listbox(htab, bg=T.FIELD, fg=T.TEXT, font=T.MONO, bd=0,
                                    highlightthickness=0, selectbackground="#2a3550", activestyle="none")
        self.hist_list.pack(fill="both", expand=True)
        self.hist_list.bind("<Double-Button-1>", self._hist_pick)
        ttk.Label(htab, text="double click = run it again", style="Muted.TLabel").pack(anchor="w", pady=(6, 0))

        # tab 3: commands you can try
        ctab = ttk.Frame(tabs, style="Panel.TFrame", padding=8)
        tabs.add(ctab, text="Commands")
        self.cmd_tree = ttk.Treeview(ctab, columns=("what",), show="tree headings", selectmode="browse")
        self.cmd_tree.heading("#0", text="Command")
        self.cmd_tree.heading("what", text="What it does")
        self.cmd_tree.column("#0", width=170)
        self.cmd_tree.column("what", width=220)
        self.cmd_tree.tag_configure("group", foreground=T.ACCENT)
        parent = ""
        for cmd, what in COMMANDS:
            if what is None:
                parent = self.cmd_tree.insert("", "end", text=cmd, open=True, tags=("group",))
            else:
                self.cmd_tree.insert(parent, "end", text=cmd, values=(what,))
        self.cmd_tree.pack(fill="both", expand=True)
        self.cmd_tree.bind("<Double-Button-1>", self._cmd_pick)
        ttk.Label(ctab, text="double click = put it in the input line", style="Muted.TLabel").pack(anchor="w", pady=(6, 0))

    # ------------------------------------------------------------ shell process

    def _start_shell(self):
        self.bridge = ShellBridge(self.binary)
        self.bridge.start(self.start_dir)
        self.fg_pids.clear()
        self.pending_bg.clear()
        self.waiting = True              # until the first READY
        self.sent_at = 0                 # no exit line for the shell's own start
        self._write("Mini Shell started. Type a command below, or click one of the buttons.\n", "info")
        self._write("Type 'help' for the builtin commands.\n\n", "info")

    def _restart(self):
        self.bridge.stop()
        self._write("\n--- restarting the shell ---\n\n", "info")
        self._start_shell()
        self.entry.configure(state="normal")
        self.run_btn.configure(state="normal")

    def _on_close(self):
        self.bridge.stop()
        self.destroy()

    # ------------------------------------------------------------ running commands

    def _run(self, line):
        line = line.strip()
        if not line:
            return
        if not self.bridge.alive():
            self._write("the shell is not running, press 'Restart shell'\n", "err")
            return
        if self.waiting:
            self._write("wait for the current command to finish (or press Stop)\n", "info")
            return
        self.entry.delete(0, "end")
        if not self.hist or self.hist[-1] != line:
            self.hist.append(line)
            self.hist_list.insert("end", line)
            self.hist_list.see("end")
        self.hist_pos = len(self.hist)

        if line == "clear":              # handled by the window, the shell would print escape codes
            self._clear()
            return

        self._write(self._short(self.cwd) + " $ ", "prompt")
        self._write(line + "\n", "cmd")
        self.waiting = True
        self.sent_at = time.time()
        self._busy(True)
        self.bridge.send(line)

    def _stop(self):
        # same as Ctrl+C in a terminal: SIGINT to the program the shell is waiting for
        for pid in list(self.fg_pids):
            ShellBridge.signal_pid(pid, signal.SIGINT)
        return "break"

    def _kill_selected(self):
        sel = self.procs.selection()
        if not sel:
            return
        pid = int(sel[0])
        if self.procs.set(sel[0], "state") != "Running":
            self._write(f"process {pid} is not running\n", "info")
            return
        if ShellBridge.signal_pid(pid, signal.SIGTERM):
            self._write(f"sent SIGTERM to process {pid}\n", "info")

    def _clear_finished(self):
        for iid in self.procs.get_children():
            if self.procs.set(iid, "state") != "Running":
                self.procs.delete(iid)

    def _busy(self, on):
        self.stop_btn.configure(state="normal" if on else "disabled")
        self.run_btn.configure(state="disabled" if on else "normal")
        if not on:
            self.fg_lbl.configure(text="idle")

    # ------------------------------------------------------------ messages from the shell

    def _poll(self):
        try:
            while True:
                kind, data = self.bridge.q.get_nowait()
                if kind == "out":
                    self._write(ANSI.sub("", data))
                elif kind == "err":
                    self._write(ANSI.sub("", data), "err")
                elif kind == "event":
                    self._event(data)
                elif kind == "ended":
                    self._ended(data)
        except Exception:
            pass
        self.after(30, self._poll)

    def _event(self, line):
        parts = line.split(" ", 3)
        kind = parts[0]

        if kind == "HELLO":
            self.shell_pid = int(parts[1])
            self.pid_lbl.configure(text=f"shell pid {self.shell_pid}")

        elif kind == "CWD":
            self.cwd = line[4:]
            shown = self._short(self.cwd)
            if len(shown) > 24:                    # long paths: keep the last folder only
                shown = "…/" + os.path.basename(shown)
            self.prompt_lbl.configure(text=shown + " $")

        elif kind == "START":                     # START pid fg|bg command
            pid, mode = int(parts[1]), parts[2]
            cmd = parts[3] if len(parts) > 3 else ""
            self.procs.insert("", 0, iid=str(pid), values=(pid, cmd, mode.upper(), "Running", ""),
                              tags=("running",))
            if mode == "fg":
                self.fg_pids.add(pid)
                self.fg_lbl.configure(text=f"waiting for pid {pid}  ({cmd})")
            else:
                self.pending_bg.append(pid)

        elif kind == "JOB":                       # JOB id last_pid
            job = int(parts[1])
            for pid in self.pending_bg:
                self.pid_job[pid] = job
            self.pending_bg.clear()
            self._update_bg()

        elif kind == "EXIT":                      # EXIT pid code   (foreground)
            pid, code = int(parts[1]), int(parts[2])
            self.fg_pids.discard(pid)
            self._finish_row(pid, code)

        elif kind == "DONE":                      # DONE job pid code   (background)
            job, last, code = int(parts[1]), int(parts[2]), int(parts[3])
            for pid, j in list(self.pid_job.items()):
                if j == job:
                    self._finish_row(pid, code if pid == last else None)
                    del self.pid_job[pid]
            cmd = self.procs.set(str(last), "cmd") if self.procs.exists(str(last)) else ""
            self._write(f"[{job}] background job finished: {cmd}  ", "job")
            self._write(self._code_text(code) + "\n", "ok" if code == 0 else "bad")
            self._update_bg()

        elif kind == "READY":                     # the shell waits for the next line
            code = int(parts[1])
            if self.waiting:
                self.waiting = False
                took = time.time() - self.sent_at if self.sent_at else 0
                # give the last output a moment to arrive before the exit line
                self.after(80, lambda: self._after_cmd(code, took))
            self._busy(False)
            self.entry.focus_set()

    def _after_cmd(self, code, took):
        if not self.sent_at:
            return
        self.sent_at = 0
        tag = "ok" if code == 0 else "bad"
        self._write(f"  {self._code_text(code)}   ({took:.2f}s)\n\n", tag)
        self.code_lbl.configure(text=f"last exit code: {code}", fg=T.GREEN if code == 0 else T.RED)

    def _ended(self, code):
        self._write(f"\nthe shell exited with code {code}. Press 'Restart shell' to start it again.\n", "info")
        self.pid_lbl.configure(text="shell stopped")
        self.waiting = False
        self._busy(False)
        self.run_btn.configure(state="disabled")
        self.code_lbl.configure(text=f"shell exit code: {code}", fg=T.MUTED)

    # ------------------------------------------------------------ small helpers

    def _finish_row(self, pid, code):
        iid = str(pid)
        if not self.procs.exists(iid):
            return
        if code is None:
            self.procs.item(iid, tags=("ok",))
            self.procs.set(iid, "state", "Done")
            return
        if code >= 128:
            state = f"Killed ({signal.Signals(code - 128).name})" if code - 128 in signal.valid_signals() else "Killed"
        else:
            state = "Exited"
        self.procs.set(iid, "state", state)
        self.procs.set(iid, "code", code)
        self.procs.item(iid, tags=("ok" if code == 0 else "bad",))

    def _update_bg(self):
        n = len(set(self.pid_job.values()))
        self.bg_lbl.configure(text=f"background jobs: {n}")

    @staticmethod
    def _code_text(code):
        if code == 0:
            return "✓ exit 0"
        if code == 127:
            return "✗ exit 127 (command not found)"
        if code >= 128:
            try:
                return f"✗ exit {code} (killed by {signal.Signals(code - 128).name})"
            except ValueError:
                pass
        return f"✗ exit {code}"

    def _short(self, path):
        home = os.path.expanduser("~")
        return "~" + path[len(home):] if path.startswith(home) else path

    def _write(self, text, tag=None):
        self.out.configure(state="normal")
        self.out.insert("end", text, tag)
        self.out.see("end")
        self.out.configure(state="disabled")

    def _clear(self):
        self.out.configure(state="normal")
        self.out.delete("1.0", "end")
        self.out.configure(state="disabled")
        return "break"

    def _hist_move(self, step):
        if not self.hist:
            return "break"
        self.hist_pos = max(0, min(len(self.hist), self.hist_pos + step))
        self.entry.delete(0, "end")
        if self.hist_pos < len(self.hist):
            self.entry.insert(0, self.hist[self.hist_pos])
        return "break"

    def _hist_pick(self, _e):
        sel = self.hist_list.curselection()
        if sel:
            self._run(self.hist_list.get(sel[0]))

    def _cmd_pick(self, _e):
        sel = self.cmd_tree.selection()
        if sel and self.cmd_tree.parent(sel[0]):
            self.entry.delete(0, "end")
            self.entry.insert(0, self.cmd_tree.item(sel[0], "text").replace(" [code]", ""))
            self.entry.focus_set()
