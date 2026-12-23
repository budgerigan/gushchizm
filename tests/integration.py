"""Exercise the actual player in an interactive terminal without using sound hardware."""
import fcntl
import os
from pathlib import Path
import pty
import re
import select
import shutil
import struct
import subprocess
import sys
import tempfile
import termios
import time
import wave

binary = str(Path(sys.argv[1]).absolute())
escape = re.compile(rb"\x1b\[\??[\d;]*[a-zA-Z]")

class Player:
    def __init__(self, path, *args, silent=True):
        self.master, self.slave = pty.openpty()
        self.resize(80, 24)
        self.initial = termios.tcgetattr(self.slave)
        flags = ["--silent"] if silent else []
        self.proc = subprocess.Popen([binary, *flags, *args], cwd=path, stdin=self.slave,
                                     stdout=self.slave, stderr=self.slave)
        self.output = bytearray()

    def resize(self, w, h):
        size = struct.pack("HHHH", h, w, 0, 0)
        fcntl.ioctl(self.slave, termios.TIOCSWINSZ, size)

    def read(self, seconds=0.15, key=b"", until=None):
        if key:
            os.write(self.master, key)
        chunk = bytearray()
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            if select.select([self.master], [], [], 0.02)[0]:
                chunk.extend(os.read(self.master, 65536))
                if until and until in escape.sub(b"", chunk):
                    break
            if self.proc.poll() is not None and not select.select([self.master], [], [], 0)[0]:
                break
        self.output.extend(chunk)
        plain = escape.sub(b"", chunk)
        if until:
            assert until in plain, (until, plain[:300])
        return plain

    def quit(self, key=b"q"):
        self.read(1, key)
        assert self.proc.wait(timeout=3) == 0
        assert termios.tcgetattr(self.slave) == self.initial, "Terminal attributes changed"
        assert b"\x1b[?25h" in self.output and b"\x1b[?1049l" in self.output
        assert b"Sanitizer" not in self.output and b"runtime error" not in self.output

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        if self.proc.poll() is None:
            self.proc.kill()
            self.proc.wait()
        os.close(self.master)
        os.close(self.slave)

def interactive(folder):
    with Player(folder, "--ascii", "--demo", "--view", "split") as p:
        first = p.read(6, until=b"Midnight Bus")
        assert b"gushchizm" in first, "Missing player title"
        p.read(.3)
        p.read(2, b" ", b"PAUSE")
        p.read(.15)
        assert not p.read(.13), "A paused screen should stay still"
        p.read(.25, b"\x1b[C")
        p.resize(81, 24)
        p.read(2, until=b"00:05")
        p.read(.15, b" ")
        for size in [(52,17), (80,24), (128,45), (42,9), (100,33)]:
            p.resize(*size)
            for key, mode in [(b"1", b"RIDGE"), (b"2", b"DECK"), (b"3", b"VECTOR"),
                              (b"4", b"SPECTRUM"), (b"5", b"SCOPE"), (b"6", b"HISTORY"),
                              (b"7", b"SPLIT")]:
                if size[0] < 52:
                    p.read(2, key, b"Resize")
                    break
                p.read(2, key, mode)
        p.read(2, b"v", b"RIDGE")
        p.read(2, b"c", b"amber")
        p.read(2, b"C", b"phosphor")
        p.read(.15, b"f")
        p.resize(105, 28)
        full = p.read(.4)
        assert full and b"Midnight Bus" not in full and b"Help" not in full
        p.read(2, b"\x1b", b"Midnight Bus")
        p.read(2, b"\t", b"QUEUE")
        p.read(.15, b"\t")
        p.read(2, b"?", b"KEYBOARD")
        p.quit(b"\x03")
        assert p.output.isascii(), "Non-ASCII graphics in --ascii mode"

def startup(folder):
    with Player(folder, "--demo", "--fullscreen", "--view", "vector",
                "--palette", "ice", "--256") as p:
        full = p.read(4, until=b"dB")
        assert b"gushchizm" not in full and b"VECTOR" not in full
        assert b"38;5;" in p.output and b"38;2;" not in p.output
        p.read(2, b"f", b"VECTOR")
        p.quit()
    for flag in ("--palette", "--view"):
        result = subprocess.run([binary, flag, "invalid"], capture_output=True, timeout=5)
        assert result.returncode and b"invalid" in result.stderr

def files(folder):
    for name in ("01 first.wav", "03 Тест.wav"):
        with wave.open(str(folder / name), "wb") as stream:
            stream.setparams((1, 2, 44100, 0, "NONE", "NONE"))
            stream.writeframes(b"\x00\x10" * 26460)
    (folder / "02 broken.mp3").write_bytes(b"not audio")
    with Player(folder, ".") as p:
        p.read(5, until=b"first.wav")
        p.read(5, until=b"Cannot play")
        p.read(5, until="Тест.wav".encode())
        p.read(5, until=b"Queue finished")
        p.quit()
    with Player(folder) as p:
        p.read(5, until=b"FILES")
        p.read(.2, b"\x1b[B")
        p.read(3, b"\r", b"RIDGE")
        p.read(2, b"o", b"FILES")
        p.quit()

def drives(folder):
    with Player(folder) as p:
        p.read(4, until=b"L Drives")
        p.read(3, b"l", b"DRIVES")
        p.read(3, b"r", b"Drive list refreshed")
        p.read(3, b"\x1b", b"FILES")
        p.read(3, b"L", b"DRIVES")
        # On Unix the first volume is the filesystem root.
        p.read(3, b"\x1b[H\r", b"<LIST>")
        p.read(3, b"\x7f", b"DRIVES")
        p.read(3, b"\x1b[C", b"FILES")
        p.read(3, b"\x1b[D", b"DRIVES")
        p.quit()
    with Player(folder, "--demo") as p:
        p.read(5, until=b"Midnight Bus")
        p.read(3, b" ", b"PAUSE")
        p.read(3, b"l", b"DRIVES")
        p.read(3, b"\x1b", b"PAUSE")
        p.read(3, b"\t", b"QUEUE")
        p.read(3, b"l", b"DRIVES")
        p.read(3, b"l", b"QUEUE")
        p.quit()

def mixed_queue(folder):
    fixtures = Path(__file__).resolve().parent / "fixtures"
    folder.mkdir()
    shutil.copyfile(fixtures / "tone.ogg", folder / "01 Трек.OGG")
    (folder / "02 broken.xm").write_bytes(b"not a module")
    shutil.copyfile(fixtures / "tone.opus", folder / "03 next.OpUs")
    shutil.copyfile(fixtures / "tone.it", folder / "04 last.IT")
    (folder / "05 ignore.txt").write_text("not audio")
    with Player(folder, ".") as p:
        p.read(5, until=b"Test tone")
        p.read(5, until=b"Cannot play")
        p.read(5, until=b"Test tone")
        p.read(5, until=b"gushchizm test")
        p.quit()
        assert b"ignore.txt" not in p.output

if sys.argv[2:] == ["--audio-test"]:
    # CI supplies an ALSA null PCM. Exercise a real audio callback and a packaged
    # AAC decoder without requiring speakers on the runner.
    track = Path(__file__).resolve().parent / "fixtures" / "tone.m4a"
    with Player(track.parent, track.name, silent=False) as p:
        p.read(10, until=b"Queue finished")
        p.quit()
        for error in (b"NO DEVICE", b"Cannot play", b"SILENT MODE"):
            assert error not in p.output, error
    print("Packaged AAC playback via ALSA passed.")
    sys.exit(0)

with tempfile.TemporaryDirectory() as temp:
    interactive(Path(temp))
    startup(Path(temp))
    drives(Path(temp))
    files(Path(temp))
    mixed_queue(Path(temp) / "mixed")
print("Controls, screen sizes, queue, auto-skip, drives, browser and terminal restoration passed.")
