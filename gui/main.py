# Start here:  python3 gui/main.py   (or: make gui)
# Builds the C shell if needed, then opens the window.

import os
import subprocess
import sys
import tkinter as tk
from tkinter import messagebox

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BINARY = os.path.join(ROOT, "build", "minishell")
PLAYGROUND = os.path.join(ROOT, "playground")      # the shell starts here, safe place for test files

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))


def build():
    r = subprocess.run(["make", "-C", ROOT], capture_output=True, text=True)
    return r.returncode == 0, r.stdout + r.stderr


def main():
    ok, log = build()           # make only rebuilds what changed
    if not ok or not os.path.exists(BINARY):
        root = tk.Tk()
        root.withdraw()
        messagebox.showerror("Mini Shell", "Could not build the shell:\n\n" + log[-1500:])
        return
    os.makedirs(PLAYGROUND, exist_ok=True)

    from window import MiniShellApp
    MiniShellApp(BINARY, PLAYGROUND).mainloop()


if __name__ == "__main__":
    main()
