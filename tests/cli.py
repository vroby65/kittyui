import base64
import errno
import fcntl
import os
import pty
import re
import select
import signal
import socket
import struct
import subprocess
import sys
import termios
import time
from pathlib import Path

program, dashboard = sys.argv[1:]
source = Path(dashboard).read_bytes()
sandbox = dict(os.environ, TERM="xterm", NO_COLOR="1")
for key in ("DISPLAY", "WAYLAND_DISPLAY"):
    sandbox.pop(key, None)


def run(*args, data=b""):
    return subprocess.run([program, *args], input=data, capture_output=True,
                          env=sandbox, timeout=5)


def check_cli():
    assert b"Usage:" in run("--help").stdout
    assert run("--backend", "bad").returncode == 2
    assert run("--validate", dashboard).returncode == 0
    assert run("--validate", "-", data=source).returncode == 0
    grid = b'root = CellGrid(80, 24, [[1, 1, "1;33;48;5;237", "Name"]], [1, 5])'
    assert run("--validate", data=grid).returncode == 0
    assert run("--validate", data=b'root = CellGrid(0, 24, [])').returncode == 1
    assert run("--validate", data=b'root = CellGrid(80, 24, [[1, 1, "oops", "x"]])').returncode == 1
    panel = b'root = CellGrid(80, 24, [], null, [Surface(1.25, 2, 20, 77, "#172338", "#456170", 14)])'
    assert run("--validate", data=panel).returncode == 0
    assert run("--validate", data=panel.replace(b"#172338", b"bad")).returncode == 1
    assert run("--validate", data=b"root = \n").returncode == 1
    assert run("--validate", data=b"x" * (1024 * 1024 + 1)).returncode == 1
    output = run(dashboard)
    assert output.returncode == 0 and b"Monitor di sistema" in output.stdout
    assert output.stdout == run(data=source).stdout
    assert output.stdout == run("--backend", "ansi", dashboard).stdout
    assert b"\x1b" not in output.stdout
    injected = run(data=b'root = TextContent("\\u001b]0;title\\u0007\\u009b")')
    assert injected.stdout == b"]0;title\n"
    chart = run(data=b'root = LineChart(["1 s", "2 s", "3 s", "4 s"], [Series("CPU", [0, 4, null, 2])])')
    assert chart.returncode == 0 and "▁█ ▅".encode() in chart.stdout
    forced = run("--backend", "kitty", dashboard)
    assert forced.returncode == 1 and b"foreground terminal" in forced.stderr


def check_text_safety():
    unicode_text = "Caffè 🍓".encode()
    rendered = run("--backend", "ansi", data=b'root = TextContent("' + unicode_text
                   + b'\\tX\\nY\\u0000\\u001b\\u007f\\u0080\\u009f\xc2\x1b\x9bZ")')
    assert rendered.returncode == 0
    assert rendered.stdout == unicode_text + "\tX\nY��Z\n".encode(), rendered.stdout

    untrusted = unicode_text + b"\t\n\r\x1b\x07\x7f\xc2\x9b\xff"
    escaped = unicode_text + r"\t\n\r\x1B\x07\x7F\x9B".encode() + "�".encode()
    for args, prefix, code in (
        ((b"--" + untrusted,), b"unknown option: --", 2),
        (("--backend", untrusted), b"unknown backend: ", 2),
        (("--", b"./missing-" + untrusted), b"could not open source file ./missing-", 1),
    ):
        result = run(*args)
        assert result.returncode == code
        hint = b"Try kittyui --help.\n" if code == 2 else b""
        assert result.stderr == b"kittyui: " + prefix + escaped + b"\n" + hint, result.stderr


class Session:
    def __init__(self, args, data=None, geometry=(24, 80, 720, 432), inherit=(), env=sandbox):
        read_end, write_end = os.pipe()
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            try:
                os.close(write_end)
                fcntl.ioctl(1, termios.TIOCSWINSZ, struct.pack("HHHH", *geometry))
                if data is not None:
                    os.dup2(read_end, 0)
                os.close(read_end)
                for fd in inherit:
                    os.set_inheritable(fd, True)
                os.execve(program, [program, *args], env)
            finally:
                os._exit(127)
        os.close(read_end)
        self.original = termios.tcgetattr(self.fd)
        if data is not None:
            os.write(write_end, data)
        os.close(write_end)
        self.log = b""
        self.waited = False

    def send(self, data):
        os.write(self.fd, data)

    def resize(self, height, width, pixels_w, pixels_h):
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ,
                    struct.pack("HHHH", height, width, pixels_w, pixels_h))

    def read(self, timeout):
        if select.select([self.fd], [], [], timeout)[0]:
            try:
                return os.read(self.fd, 65536)
            except OSError as error:
                if error.errno == errno.EIO:
                    return b""
                raise
        return None

    def until(self, condition):
        deadline = time.monotonic() + 5
        while not condition(self.log) and time.monotonic() < deadline:
            value = self.read(0.1)
            if value == b"":
                break
            self.log += value or b""
        assert condition(self.log), (self.log[:350], self.log[-200:])
        return self.log

    def finish(self, expected, *, diagnostic=b"", paste_reset=b"\x1b[?2004l"):
        cleanup = paste_reset + b"\x1b[?1049l"
        self.until(lambda output: cleanup in output and diagnostic in output)
        _, status = os.waitpid(self.pid, 0)
        self.waited = True
        assert os.waitstatus_to_exitcode(status) == expected
        assert termios.tcgetattr(self.fd) == self.original, "termios leaked"
        assert b"\x1b[?1049h\x1b[?2004h" in self.log
        if diagnostic:
            assert diagnostic in self.log.partition(cleanup)[2]
        else:
            assert self.log.endswith(cleanup)

    def __enter__(self):
        return self

    def __exit__(self, *_):
        if not self.waited:
            try:
                os.kill(self.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            os.waitpid(self.pid, 0)
        os.close(self.fd)


packet_pattern = re.compile(rb"\x1b_G([^;\x1b]+);([A-Za-z0-9+/=]+)\x1b\\")


def frames(log):
    result = []
    header = None
    for match in packet_pattern.finditer(log):
        fields, encoded = match.groups()
        if b"a=T," in fields:
            header = dict(field.split(b"=", 1) for field in fields.split(b","))
            payload = bytearray()
        if header is not None:
            assert len(encoded) <= 4096 and len(encoded) % 4 == 0
            payload.extend(base64.b64decode(encoded, validate=True))
            if fields.endswith(b"m=0"):
                assert payload[:8] == b"\x89PNG\r\n\x1a\n"
                assert payload[-8:-4] == b"IEND"
                result.append((header, bytes(payload)))
                header = None
    return result


def check_bcon_grid_stream():
    grid = b'root = CellGrid(80, 24, [[1, 1, "1;33", "Name"]])\npaint\nquit\n'
    with Session(["--grid-stream"], grid, env=dict(sandbox, TERM_PROGRAM="bcon")) as session:
        query = re.compile(rb"\x1b_Gi=(\d+),s=1,v=1,a=q,")
        image_id = query.search(session.until(query.search))[1]
        time.sleep(0.75)
        session.send(b"\x1b_Gi=" + image_id + b";OK\x1b\\\x1b[?62;1;4;22c")
        session.until(lambda output: len(frames(output)) == 1 and b"\x1b\\\x1b[Xok\r\n" in output)
        _, status = os.waitpid(session.pid, 0)
        session.waited = True
        assert os.waitstatus_to_exitcode(status) == 0
        assert termios.tcgetattr(session.fd) == session.original


def check_graphics():
    with Session([], source) as session:
        query = rb"\x1b_Gi=(\d+),s=1,v=1,a=q,t=d,f=24;AAAA\x1b\\\x1b\[c"
        log = session.until(lambda output: re.search(query, output))
        image_id = re.search(query, log)[1]
        session.send(b"\x1b_Gi=" + image_id + b";OK\x1b\\\x1b[?1;2c")
        session.until(lambda output: len(frames(output)) == 1)
        header, png = frames(session.log)[0]
        assert header[b"c"] == b"80" and header[b"r"] == b"24"
        assert struct.unpack_from(">II", png, 16) == (720, 432)
        session.resize(17, 53, 530, 340)
        session.until(lambda output: len(frames(output)) == 2)
        replacement, resized = frames(session.log)[1]
        assert replacement[b"i"] != header[b"i"]
        assert struct.unpack_from(">II", resized, 16) == (530, 340)
        session.until(lambda output: b"a=d,d=I,i=" + header[b"i"] + b",q=2" in output)
        session.send(b"\x1b[")
        time.sleep(0.03)
        session.send(b"14~")
        session.until(lambda output: len(frames(output)) == 3)
        assert frames(session.log)[2][1] != resized
        session.send(b"\x1b[F")
        session.until(lambda output: len(frames(output)) == 4)
        assert frames(session.log)[3][1] != frames(session.log)[2][1]
        session.send(b"\x1b[21~")
        session.finish(0)

    with Session(["--backend", "kitty", dashboard], geometry=(24, 80, 0, 0)) as session:
        session.until(lambda output: b"\x1b[14t" in output)
        session.send(b"\x1b[4;456;800t")
        session.until(lambda output: len(frames(output)) == 1)
        assert struct.unpack_from(">II", frames(session.log)[0][1], 16) == (800, 456)
        os.kill(session.pid, signal.SIGTERM)
        session.finish(128 + signal.SIGTERM)

    with Session([dashboard]) as session:
        session.until(lambda output: b"\x1b[c" in output)
        session.send(b"\x1b[?1;2c")
        session.until(lambda output: b"Monitor di sistema" in output)
        _, status = os.waitpid(session.pid, 0)
        session.waited = True
        assert os.waitstatus_to_exitcode(status) == 0
        assert termios.tcgetattr(session.fd) == session.original
        assert b"\x1b[?1049h" not in session.log and not frames(session.log)
        assert b"\x1b[?2004h" not in session.log


def check_exit_button():
    button = b'root = Button("Esci", @Exit())'
    ansi = run("--backend", "ansi", data=button)
    assert ansi.returncode == 0 and b"[ Esci ]" in ansi.stdout
    with Session(["--backend", "kitty"], button) as session:
        session.until(lambda output: len(frames(output)) == 1)
        assert b"\x1b[?1000h\x1b[?1006h" in session.log
        session.send(b"\x1b[<0;70;20M\x1b[<0;70;20m\x1b[15~")
        session.until(lambda output: len(frames(output)) == 2)
        session.send(b"\x1b[<0;5;3M")
        session.send(b"\x1b[<0;5;3m")
        session.finish(0)
        assert b"\x1b[?1000l\x1b[?1006l" in session.log

    with Session(["--backend", "kitty"], button) as session:
        session.until(lambda output: len(frames(output)) == 1)
        session.send(b"\r\x1b[15~")
        session.until(lambda output: len(frames(output)) == 2)
        session.send(b"\t")
        session.until(lambda output: len(frames(output)) == 3)
        assert frames(session.log)[1][1] != frames(session.log)[2][1]
        session.send(b"\r")
        session.finish(0)


def check_calculator():
    source = b"root = Calculator()"
    assert run("--validate", data=source).returncode == 0
    with Session(["--backend", "kitty"], source, geometry=(28, 80, 720, 504)) as session:
        session.until(lambda output: len(frames(output)) == 1)
        original = frames(session.log)[0][1]
        session.send(b"12,5*2=")
        session.until(lambda output: len(frames(output)) == 2)
        assert frames(session.log)[1][1] != original
        session.send(b"c")
        session.until(lambda output: len(frames(output)) == 3)
        assert frames(session.log)[2][1] == original
        session.send(b"\x1b[21~")
        session.finish(0)


def check_split_paste():
    with Session(["--backend", "kitty"], b"root = Calculator()") as session:
        session.until(lambda output: len(frames(output)) == 1)
        original = frames(session.log)[0][1]
        session.send(b"\x1b")  # Escape from the keyboard, followed by a split paste opener.
        time.sleep(0.03)
        session.send(b"\x1b[20")
        time.sleep(0.03)
        session.send(b"0~" + b"x" * 2048 + b"12,5*2=\t\rq\x1b[21~\x03\x1a\x1c")
        session.resize(25, 80, 720, 432)
        session.until(lambda output: len(frames(output)) == 2)
        assert frames(session.log)[1][1] == original
        session.resize(24, 80, 0, 0)
        session.until(lambda output: b"\x1b[14t" in output and len(frames(output)) == 3)
        assert frames(session.log)[2][1] == original
        session.send(b"\x1b[2")
        time.sleep(0.03)
        session.send(b"01~12,5*2=")
        session.until(lambda output: len(frames(output)) == 4)
        assert frames(session.log)[3][1] != original
        session.send(b"\x1b[4;456;800t")
        session.until(lambda output: len(frames(output)) == 5)
        assert struct.unpack_from(">II", frames(session.log)[4][1], 16) == (800, 456)
        session.send(b"\x03")
        session.finish(128 + signal.SIGINT)

    with Session(["--backend", "kitty"], b"root = Calculator()") as session:
        session.until(lambda output: b"\x1b[?2004$p" in output)
        session.send(b"\x1b[?2004;1$y")
        session.until(lambda output: len(frames(output)) == 1)
        session.send(b"q")
        session.finish(0, paste_reset=b"\x1b[?2004h")
        assert b"\x1b[?2004l" not in session.log


def check_treemap_session():
    source = b'root = Treemap([Tile("Apps", 3, "3 GiB", @Emit(42)), Tile("file", 1, "1 GiB")])'
    assert run("--validate", data=source).returncode == 0
    reader, writer = socket.socketpair()
    with reader, writer, Session(
        ["--backend", "kitty", "--session-fd", str(writer.fileno())],
        source, inherit=(writer.fileno(),),
    ) as session:
        writer.close()
        reader.settimeout(4)
        with reader.makefile("rb") as events:
            session.until(lambda output: len(frames(output)) == 1)
            click = b"\x1b[<0;10;5M\x1b[<0;10;5m"
            session.send(b"\x1b[200~\t\r" + click + b"\x1b[201~\x1b[15~")
            session.until(lambda output: len(frames(output)) == 2)
            assert frames(session.log)[0][1] == frames(session.log)[1][1]
            assert not select.select([reader], [], [], 0)[0], "pasted input emitted a session event"
            session.send(click)
            assert events.readline() == b'{"id":42}\n'
            reader.sendall(b'root = Card([CardHeader("Apps"), Button("Esci", @Exit())])\n')
            session.until(lambda output: len(frames(output)) == 3)
            assert frames(session.log)[1][1] != frames(session.log)[2][1]
            assert session.log.count(b"\x1b[?1049h") == 1
            session.send(b"\t\r")
            session.finish(0)


def check_session_error_cleanup():
    reader, writer = socket.socketpair()
    with reader, writer, Session(
        ["--backend", "kitty", "--session-fd", str(writer.fileno())],
        b'root = Button("Update", @Emit(1))', inherit=(writer.fileno(),),
    ) as session:
        writer.close()
        reader.settimeout(4)
        session.until(lambda output: len(frames(output)) == 1)
        session.send(b"\t\r")
        with reader.makefile("rb") as events:
            assert events.readline() == b'{"id":1}\n'
        reader.sendall(b"root = Unknown()\n")
        session.finish(1, diagnostic=b"unsupported component Unknown")


check_cli()
check_text_safety()
check_bcon_grid_stream()
check_graphics()
check_exit_button()
check_calculator()
check_split_paste()
check_treemap_session()
check_session_error_cleanup()
