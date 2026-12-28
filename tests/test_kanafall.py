#!/usr/bin/env python3
"""Runs kanafall in a pseudo terminal and looks at the screen.

Needs pyte (pip install pyte). KANAFALL=/path/to/kanafall tests another program.
"""
import fcntl, os, pty, re, resource, select, signal, struct, sys, termios, time, traceback, unittest

import pyte

PROGRAM = os.environ.get("KANAFALL", os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "kanafall"))
KATAKANA = {chr(c) for c in range(0xFF66, 0xFF9E)}


class Terminal:
    def __init__(self, *args, rows=24, cols=80, env=None, unset=(), shell=False):
        self.screen = pyte.Screen(cols, rows)
        self.stream = pyte.ByteStream(self.screen)
        self.output = b""
        self.status = None
        self.at_end = False
        self.master, slave = pty.openpty()
        self.slave = slave
        self.resize(rows, cols)
        self.before = termios.tcgetattr(slave)
        environment = {**os.environ, "TERM": "xterm-256color", "COLORTERM": "", **(env or {})}
        for name in unset:
            environment.pop(name, None)
        self.pid = os.fork()
        if self.pid == 0:
            os.setsid()
            fcntl.ioctl(slave, termios.TIOCSCTTY, 0)
            for fd in (0, 1, 2):
                os.dup2(slave, fd)
            os.closerange(3, 64)
            if shell:
                self.act_as_shell()
            os.execve(PROGRAM, [PROGRAM, *args], environment)

    def act_as_shell(self):
        """Starts the program as a job, which Ctrl-z can stop. Returns in the job. When that
        ends, it says whether the terminal is as before: on macOS, nobody can look at it
        any more when the shell has ended, too."""
        signal.signal(signal.SIGTTOU, signal.SIG_IGN)
        job = os.fork()
        if job == 0:
            os.setpgid(0, 0)
            os.tcsetpgrp(0, os.getpid())
            signal.signal(signal.SIGTTOU, signal.SIG_DFL)
            return
        for number in (signal.SIGTERM, signal.SIGHUP):
            signal.signal(number, lambda number, _: os.kill(job, number))
        while True:
            _, status = os.waitpid(job, os.WUNTRACED)
            if not os.WIFSTOPPED(status):
                os.write(1, b"RESTORED" if termios.tcgetattr(0) == self.before else b"CHANGED")
                os._exit(os.waitstatus_to_exitcode(status))
            os.tcsetpgrp(0, os.getpgrp())
            os.write(1, b"STOPPED")
            os.read(0, 1)
            os.tcsetpgrp(0, job)
            os.killpg(job, signal.SIGCONT)

    def resize(self, rows, cols):
        fcntl.ioctl(self.slave, termios.TIOCSWINSZ, struct.pack("HHHH", rows, cols, 0, 0))
        self.screen.resize(rows, cols)

    def has_output(self, seconds):
        if self.at_end:
            time.sleep(seconds)
        return not self.at_end and bool(select.select([self.master], [], [], seconds)[0])

    def read(self):
        """There is nothing more to read on macOS when the program has ended."""
        data = os.read(self.master, 1 << 16)
        self.at_end = not data
        return data

    def run(self, seconds=0.4):
        """Reads what the program writes. Returns when it ends, or after some time."""
        end = time.time() + seconds
        while time.time() < end:
            if self.has_output(0.02):
                data = self.read()
                self.output += data
                # pyte does not know synchronized output and italic letters of it
                self.stream.feed(re.sub(rb"\x1b\[\?2026[hl]", b"", data))
            elif self.ended():
                break
        return self

    def ended(self):
        if self.status is None:
            pid, status = os.waitpid(self.pid, os.WNOHANG)
            if pid:
                self.status = os.waitstatus_to_exitcode(status)
        return self.status is not None

    def wait_end(self, seconds=20):
        end = time.time() + seconds
        while time.time() < end and not self.ended():
            self.run(0.05)
        while self.ended() and self.has_output(0):
            self.run(0.05)  # the rest of the output
        return self.ended()

    def key(self, text):
        os.write(self.master, text.encode())
        return self

    def characters(self):
        return {cell.data for line in self.screen.buffer.values() for cell in line.values()} - {" ", ""}

    def text(self):
        return "\n".join(self.screen.display)

    def close(self):
        if not self.ended():
            os.kill(self.pid, signal.SIGKILL)
        # On macOS, a process only ends when everything that it has written was read.
        while not self.ended():
            if self.has_output(0.02):
                self.read()
        for fd in (self.master, self.slave):
            try:
                os.close(fd)
            except OSError:
                pass


class Tests(unittest.TestCase):
    def start(self, *args, **kwargs):
        terminal = Terminal(*args, **kwargs)
        self.addCleanup(terminal.close)
        return terminal

    def test_rain_falls(self):
        t = self.start("--seed=1", "-u1").run(1)
        self.assertGreater(len(t.characters()), 40)
        used = {x for line in t.screen.buffer.values() for x, cell in line.items() if cell.data != " "}
        self.assertTrue(all(x % 2 == 0 for x in used), "streams are two columns apart")

    def test_every_option_of_the_original_is_accepted(self):
        for args in (["-a"], ["-b"], ["-B"], ["-c"], ["-f"], ["-l"], ["-L"], ["-n"], ["-r"], ["-o"], ["-s"], ["-m"],
                     ["-x"], ["-k"], ["-M", "hi"], ["-u", "3"], ["-C", "red"], ["-abkrsu", "0"], ["-ocB"]):
            t = self.start(*args, "--frames=8")
            self.assertTrue(t.wait_end(), args)
            self.assertEqual(0, t.status, args)
        self.assertIn(b"3.", self.start("-V").run().output)
        self.assertIn(b"Usage", self.start("-h").run().output)
        t = self.start("-Z").run()
        self.assertTrue(t.wait_end())
        self.assertEqual(1, t.status)

    def test_japanese_characters(self):      # abishekvashok/cmatrix#57 #138 #198 #202 #206
        for args in (["-c"], ["-c", "-b"], ["-c", "-o"], ["-F"]):
            t = self.start(*args, "--seed=2", "-u1").run(1)
            shown = t.characters()
            self.assertGreater(len(shown & KATAKANA), 20, args)
            self.assertLessEqual(shown, KATAKANA | set("0123456789:.=*+-<>|\"&"), args)

    def test_own_characters(self):           # 193 196 205
        t = self.start("--chars=01", "--seed=3", "-u1").run(1)
        self.assertLessEqual({"0", "1"}, t.characters())
        self.assertLessEqual(t.characters(), set("01"))

    def test_wide_characters_leave_nothing_behind(self):
        t = self.start("--chars=漢字", "--seed=3", "-u1").run(1)
        self.assertEqual(set("漢字"), t.characters())
        for line in t.screen.buffer.values():
            for x, cell in line.items():
                self.assertFalse(cell.data in "漢字" and cell.data and x % 2, "in an odd column")
        t.key("c").run(0.2)
        t.key("p")

    def test_terminal_is_restored(self):
        for how in ("q", "\x03", "\x1c", signal.SIGTERM, signal.SIGHUP):
            t = self.start("-F", shell=True).run(0.4)
            if isinstance(how, str):
                t.key(how)
            else:
                os.kill(t.pid, how)
            self.assertTrue(t.wait_end(), how)
            self.assertEqual(0, t.status, how)
            self.assertTrue(t.output.endswith(b"\x1b[?25h\x1b[?1049lRESTORED"), (how, t.output[-60:]))

    def test_screensaver(self):
        t = self.start("-s").run(0.2)
        self.assertFalse(t.ended())
        self.assertTrue(t.key("x").wait_end())

    def test_lock(self):
        t = self.start("-L").run(0.2)
        t.key("q\x03\x1a").run(0.3)
        self.assertFalse(t.ended())
        self.assertIn("Computer locked.", t.text())
        os.kill(t.pid, signal.SIGTERM)
        self.assertTrue(t.wait_end())
        self.assertIn("mine", self.start("-M", "mine", "-L").run(0.2).text())

    def test_message(self):                  # wide characters and several lines
        t = self.start("-M", "abc\nこんにちは", rows=11, cols=40).run(0.2)
        lines = t.screen.display
        self.assertEqual("abc", lines[4][16:21].strip(), t.text())
        self.assertIn("こ", lines[5])

    def test_colors(self):                   # 178 180 200
        def codes(*args, **env):
            t = self.start("--seed=1", "-u1", "--frames=40", *args, env=env)
            t.wait_end()
            return set(re.findall(rb"\x1b\[(0[0-9;]*)m", t.output))
        self.assertEqual({b"0;32", b"0;37", b"0"}, codes())
        self.assertEqual({b"0;30", b"0;37", b"0"}, codes("-C", "black"))
        self.assertIn(b"0;38;5;208", codes("-C", "#ff8700"))
        self.assertIn(b"0;38;2;255;136;0", codes("-C", "#ff8800", COLORTERM="truecolor"))
        mixed = codes("-C", "red,#0000ff,white", COLORTERM="truecolor")
        self.assertLessEqual({b"0;38;2;205;0;0", b"0;38;2;0;0;255", b"0;38;2;229;229;229"}, mixed)
        for bad in ("pink", "#12345", "red,,blue", "", "#gggggg"):
            t = self.start("-C", bad)
            self.assertTrue(t.wait_end())
            self.assertEqual(1, t.status, bad)
            self.assertNotIn(b"\x1b[?1049h", t.output)

    def test_background_stays_transparent(self):     # 89 182
        t = self.start("--frames=30", "-F", env={"COLORTERM": "truecolor"})
        t.wait_end()
        self.assertFalse(re.findall(rb"\x1b\[[0-9;]*(?<![0-9])(4[0-9]|48)[;m]", re.sub(rb"38;2;\d+;\d+;\d+", b"", t.output)))

    def test_resize(self):                   # 219 221
        t = self.start("-u1").run(0.3)
        for rows, cols in ((40, 120), (1, 1), (3, 2), (2, 300), (30, 7), (24, 80)):
            t.resize(rows, cols)
            os.kill(t.pid, signal.SIGWINCH)
            t.run(0.3)
            self.assertFalse(t.ended(), (rows, cols))
        t.run(0.8)
        self.assertGreater(len(t.characters()), 30)
        bottom = "".join(t.screen.display[20:])
        self.assertTrue(bottom.strip(), "the rain reaches the new lines")

    def test_small_terminals(self):
        for size in ((1, 1), (2, 2), (3, 5), (1, 80), (24, 1)):
            for args in ([], ["-F"], ["-o"], ["-M", "a message"], ["--chars=漢"]):
                t = self.start("--frames=30", "-u0", *args, rows=size[0], cols=size[1])
                self.assertTrue(t.wait_end(), (size, args))
                self.assertEqual(0, t.status, (size, args))

    def test_without_term(self):             # 174 220
        t = self.start("--frames=5", "-f", unset=["TERM"])
        self.assertTrue(t.wait_end())
        self.assertEqual(0, t.status)

    def test_same_seed_same_rain(self):
        def output(seed, *args):
            t = self.start(f"--seed={seed}", "--frames=60", "-u0", *args)
            t.wait_end()
            return t.output
        for args in ([], ["-F"], ["-o", "-r"]):
            self.assertEqual(output(7, *args), output(7, *args))
        self.assertNotEqual(output(7), output(8))

    def test_ctrl_z_gives_the_terminal_back(self):
        t = self.start(shell=True).run(0.3)
        t.key("\x1a").run(0.4)
        self.assertTrue(t.output.endswith(b"\x1b[?25h\x1b[?1049lSTOPPED"), t.output[-60:])
        self.assertEqual(t.before, termios.tcgetattr(t.slave))
        t.key("\n").run(0.4)
        self.assertEqual(2, t.output.count(b"\x1b[?1049h"))
        self.assertTrue(t.key("q").wait_end())
        self.assertEqual(0, t.status)

    def test_ends_with_its_terminal(self):   # 225
        t = self.start().run(0.2)
        os.close(t.slave)
        os.close(t.master)
        end = time.time() + 3
        while time.time() < end and not t.ended():
            time.sleep(0.05)
        self.assertTrue(t.ended())

    def test_keys(self):
        t = self.start("--seed=4", "-u1").run(0.5)
        t.output = b""
        t.key("!").run(0.3)
        self.assertIn(b"\x1b[0;31m", t.output)
        t.key("c").run(1.2)
        self.assertGreater(len(t.characters() & KATAKANA), 10)
        t.key("f").run(0.3)
        t.key("p").run(0.2)
        t.output = b""
        t.run(0.4)
        self.assertEqual(b"", re.sub(rb"\x1b\[\?2026[hl]", b"", t.output), "nothing moves in a pause")

    def test_does_not_keep_the_processor_busy(self):
        start = resource.getrusage(resource.RUSAGE_CHILDREN).ru_utime
        t = self.start("--frames=50", rows=50, cols=200)
        self.assertTrue(t.wait_end(6))
        self.assertLess(resource.getrusage(resource.RUSAGE_CHILDREN).ru_utime - start, 0.5)

    def test_output_that_is_no_terminal(self):
        read, write = os.pipe()
        pid = os.fork()
        if pid == 0:
            os.dup2(write, 1)
            os.dup2(write, 2)
            os.execv(PROGRAM, [PROGRAM])
        self.assertEqual(1, os.waitstatus_to_exitcode(os.waitpid(pid, 0)[1]))
        self.assertIn(b"not a terminal", os.read(read, 1000))


if __name__ == "__main__":
    signal.alarm(150)  # if a test waits forever, end there with a traceback
    signal.signal(signal.SIGALRM, lambda *_: sys.exit("".join(traceback.format_stack())))
    unittest.main(verbosity=1)
