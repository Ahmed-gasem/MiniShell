# Talks to the C shell (build/minishell).
#
# The window never runs commands by itself. It starts the real shell as a child process and:
#   - writes what you type to the shell's stdin
#   - reads the shell's stdout / stderr  -> shown in the terminal area
#   - reads a 3rd pipe with short status lines (START / EXIT / DONE / CWD / READY)
#     -> used for the process table and the exit codes
# Everything read in the background threads goes into a queue, the window empties it.

import os
import queue
import signal
import subprocess
import threading


class ShellBridge:
    def __init__(self, binary):
        self.binary = os.path.abspath(binary)
        self.q = queue.Queue()
        self.proc = None

    def start(self, cwd=None):
        ev_read, ev_write = os.pipe()
        env = dict(os.environ, MINISHELL_EVENT_FD=str(ev_write), TERM="dumb")
        self.proc = subprocess.Popen(
            [self.binary],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            pass_fds=(ev_write,), env=env, cwd=cwd or os.path.expanduser("~"),
        )
        os.close(ev_write)          # only the shell writes to it now

        threading.Thread(target=self._read_stream, args=(self.proc.stdout, "out"), daemon=True).start()
        threading.Thread(target=self._read_stream, args=(self.proc.stderr, "err"), daemon=True).start()
        threading.Thread(target=self._read_events, args=(ev_read,), daemon=True).start()
        threading.Thread(target=self._watch, daemon=True).start()

    # ---- background threads ----

    def _read_stream(self, stream, kind):
        fd = stream.fileno()
        while True:
            data = os.read(fd, 4096)
            if not data:
                break
            self.q.put((kind, data.decode("utf-8", "replace")))

    def _read_events(self, fd):
        with os.fdopen(fd, "r", encoding="utf-8", errors="replace") as f:
            for line in f:
                self.q.put(("event", line.rstrip("\n")))

    def _watch(self):
        code = self.proc.wait()
        self.q.put(("ended", code))

    # ---- called by the window ----

    def alive(self):
        return self.proc is not None and self.proc.poll() is None

    def send(self, line):
        if not self.alive():
            return False
        try:
            self.proc.stdin.write((line + "\n").encode())
            self.proc.stdin.flush()
            return True
        except (BrokenPipeError, OSError):
            return False

    @staticmethod
    def signal_pid(pid, sig=signal.SIGTERM):
        try:
            os.kill(pid, sig)
            return True
        except ProcessLookupError:
            return False

    def stop(self):
        if self.alive():
            try:
                self.proc.stdin.close()
            except OSError:
                pass
            try:
                self.proc.wait(timeout=1)
            except subprocess.TimeoutExpired:
                self.proc.kill()
