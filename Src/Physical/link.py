"""The Link between the PC and the Board: the kit's firmware must answer as docs/protocol.md says.

kit.py link runs it. The song in the play test is silent unless a tone is asked for.
"""
import binascii
import ctypes
import math
import os
import statistics
import struct
import subprocess
import time
from ctypes import wintypes
from pathlib import Path

HERE = Path(__file__).resolve().parent
CORE = HERE.parent / "core"

# docs/protocol.md
BAUD = 921_600
SYNC, MAX_PAYLOAD = 0xA5, 1024
HELLO, START, BEATS, PCM, STOP, HELLO_ACK, STATUS, LOG = 0x01, 0x02, 0x03, 0x04, 0x05, 0x81, 0x82, 0x83
IDLE, LOADING, PLAYING, DONE = 0, 1, 2, 3
RATE, BUFFER_BYTES = 22_050, 65_536
HOLD_S, BEGIN_AFTER_S, STATUS_MS = 3.0, 3.0, 20


# ---------------------------------------------------------------- the two ways to reach a Board

class SerialPort:
    """A COM port through the Windows API, so that nothing has to be installed."""

    class Settings(ctypes.Structure):
        """The DCB structure of winbase.h."""
        _fields_ = [("size", wintypes.DWORD), ("baud", wintypes.DWORD), ("flags", wintypes.DWORD),
                    ("reserved", wintypes.WORD), ("xon", wintypes.WORD), ("xoff", wintypes.WORD),
                    ("bits", ctypes.c_ubyte), ("parity", ctypes.c_ubyte), ("stop", ctypes.c_ubyte),
                    ("chars", ctypes.c_char * 5), ("reserved1", wintypes.WORD)]

    def __init__(self, name: str):
        """Opens name at 921,600 baud 8N1; reads return at once with what is there, or after 5 ms."""
        self.api = api = ctypes.WinDLL("kernel32", use_last_error=True)
        api.CreateFileW.restype = wintypes.HANDLE
        api.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, ctypes.c_void_p,
                                    wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE]
        for call in (api.ReadFile, api.WriteFile):
            call.argtypes = [wintypes.HANDLE, ctypes.c_void_p, wintypes.DWORD, ctypes.POINTER(wintypes.DWORD), ctypes.c_void_p]
        for call in (api.GetCommState, api.SetCommState):
            call.argtypes = [wintypes.HANDLE, ctypes.POINTER(self.Settings)]
        api.SetCommTimeouts.argtypes = [wintypes.HANDLE, ctypes.c_void_p]
        api.SetupComm.argtypes = [wintypes.HANDLE, wintypes.DWORD, wintypes.DWORD]
        api.PurgeComm.argtypes = [wintypes.HANDLE, wintypes.DWORD]
        api.CloseHandle.argtypes = [wintypes.HANDLE]

        self.handle = api.CreateFileW(rf"\\.\{name}", 0xC0000000, 0, None, 3, 0, None)
        if self.handle == wintypes.HANDLE(-1).value:
            why = {2: "no such port: is the kit plugged in?", 5: "another program holds it: close the App"}
            code = ctypes.get_last_error()
            raise SystemExit(f"{name} does not open: {why.get(code, f'Windows error {code}')}")
        s = self.Settings()
        s.size = ctypes.sizeof(s)
        api.GetCommState(self.handle, ctypes.byref(s))
        s.baud, s.bits, s.parity, s.stop, s.flags = BAUD, 8, 0, 0, 1
        if not api.SetCommState(self.handle, ctypes.byref(s)):
            raise SystemExit(f"{name} refuses {BAUD} baud")
        api.SetupComm(self.handle, 1 << 16, 1 << 16)
        # 0xFFFFFFFF twice: a read ends with the first bytes that are there, or after 5 ms with none.
        api.SetCommTimeouts(self.handle, (wintypes.DWORD * 5)(0xFFFFFFFF, 0xFFFFFFFF, 5, 0, 2000))
        self.pause(0.1)  # the ST-LINK needs a moment to change its baud rate
        api.PurgeComm(self.handle, 0xF)

    def now(self) -> float:
        """Seconds on the PC's clock."""
        return time.perf_counter()

    def pause(self, seconds: float) -> None:
        """Waits without reading."""
        time.sleep(seconds)

    def read(self) -> bytes:
        """The bytes that have arrived; waits at most 5 ms for the first."""
        buffer, n = ctypes.create_string_buffer(4096), wintypes.DWORD()
        if not self.api.ReadFile(self.handle, buffer, 4096, ctypes.byref(n), None):
            raise SystemExit("the port is gone: was the cable pulled?")
        return buffer.raw[:n.value]

    def write(self, data: bytes) -> None:
        """Sends data."""
        n = wintypes.DWORD()
        if not self.api.WriteFile(self.handle, data, len(data), ctypes.byref(n), None) or n.value != len(data):
            raise SystemExit("the port took only part of the data: was the cable pulled?")

    def close(self) -> None:
        """Gives the port back."""
        self.api.CloseHandle(self.handle)


class SimulatedPort:
    """core/board.c on the PC. Its clock moves only when the test reads, so a run takes a second."""
    BYTES_PER_MS = BAUD // 10_000
    BLOCK = 256  # samples in one half of the DAC's buffer

    def __init__(self):
        """Compiles the library if a source is newer, and starts a fresh Board."""
        self.compile()
        self.board = ctypes.CDLL(str(HERE / "build/link_sim.dll"))
        self.board.sim_init()
        self.ms, self.samples, self.loudest = 0, 0.0, 0
        self.to_board, self.to_pc = bytearray(), bytearray()

    @staticmethod
    def compile() -> None:
        """Builds build/link_sim.dll from core/ and link_sim.c."""
        dll = HERE / "build/link_sim.dll"
        newest = max(f.stat().st_mtime for f in [HERE / "link_sim.c", *CORE.glob("*.[ch]")])
        if dll.exists() and dll.stat().st_mtime > newest:
            return
        dll.parent.mkdir(exist_ok=True)
        # Relative paths: MinGW's linker cannot write to an absolute path with non-ASCII letters.
        core = os.path.relpath(CORE, HERE).replace("\\", "/")
        r = subprocess.run([os.environ.get("CC", "gcc"), "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-shared", "-static",
                            f"-I{core}", "link_sim.c", f"{core}/board.c", f"{core}/link.c", f"{core}/beat.c",
                            "-o", "build/link_sim.dll"], cwd=HERE, capture_output=True, text=True)
        if r.returncode:
            raise SystemExit(r.stderr)

    def now(self) -> float:
        """Seconds of simulated time."""
        return self.ms / 1000

    def pause(self, seconds: float) -> None:
        """Lets the Board run on; what it sends waits in the port."""
        for _ in range(round(seconds * 1000)):
            self.step()

    def step(self) -> None:
        """One millisecond: the UART's bytes, the DAC's samples, the main loop."""
        self.ms += 1
        chunk = bytes(self.to_board[:self.BYTES_PER_MS])
        del self.to_board[:self.BYTES_PER_MS]
        self.board.sim_receive(chunk, len(chunk), self.ms)
        self.samples += RATE / 1000
        while self.samples >= self.BLOCK:
            self.samples -= self.BLOCK
            self.loudest = max(self.loudest, self.board.sim_render(self.BLOCK))
        out = ctypes.create_string_buffer(self.board.sim_frame_bytes())
        n = self.board.sim_poll(self.ms, int(self.samples), out)
        self.to_pc += out.raw[:n]

    def read(self) -> bytes:
        """What the Board has sent, after one more millisecond."""
        self.step()
        data = bytes(self.to_pc)
        self.to_pc.clear()
        return data

    def write(self, data: bytes) -> None:
        """Queues data; it reaches the Board at the speed of the real UART."""
        self.to_board += data

    def close(self) -> None:
        """Nothing to give back."""


# ---------------------------------------------------------------- frames

def frame(kind: int, payload: bytes = b"") -> bytes:
    """One frame: SYNC, TYPE, LEN, payload, CRC-16/CCITT-FALSE."""
    body = struct.pack("<BH", kind, len(payload)) + payload
    return bytes([SYNC]) + body + struct.pack("<H", binascii.crc_hqx(body, 0xFFFF))


class Link:
    """The App's side: sends frames, and sorts what comes back."""

    def __init__(self, port):
        """Listens on port."""
        self.port, self.buffer, self.bad, self.logs = port, bytearray(), 0, []

    def send(self, kind: int, payload: bytes = b"") -> None:
        """Sends one frame."""
        self.port.write(frame(kind, payload))

    def receive(self) -> list:
        """The whole frames that have arrived: (seconds, type, payload)."""
        self.buffer += self.port.read()
        now, got = self.port.now(), []
        while True:
            at = self.buffer.find(SYNC)
            if at != 0:
                del self.buffer[:at if at > 0 else len(self.buffer)]
            if len(self.buffer) < 4:
                return got
            kind, n = struct.unpack_from("<BH", self.buffer, 1)
            if n <= MAX_PAYLOAD and len(self.buffer) < n + 6:
                return got
            payload = bytes(self.buffer[4:4 + n])
            if n > MAX_PAYLOAD or bytes(self.buffer[:n + 6]) != frame(kind, payload):
                # Not a frame: look for the next SYNC inside it.
                self.bad += 1
                del self.buffer[:1]
                continue
            del self.buffer[:n + 6]
            if kind == LOG:
                self.logs.append(payload.decode("ascii", "replace"))
            got.append((now, kind, payload))

    def wait(self, kind: int, seconds: float):
        """The first frame of that type within seconds, or None."""
        end = self.port.now() + seconds
        while self.port.now() < end:
            for f in self.receive():
                if f[1] == kind:
                    return f
        return None

    def drain(self, seconds: float = 0.05) -> None:
        """Throws away what is still on its way."""
        end = self.port.now() + seconds
        while self.port.now() < end:
            self.receive()


def status(payload: bytes) -> dict:
    """The fields of a STATUS frame."""
    names = ("state", "reserved", "underruns", "played", "credit", "buffered")
    return dict(zip(names, struct.unpack("<BBHIII", payload)))


# ---------------------------------------------------------------- the tests

class Report:
    """Prints one line per finding and counts the failures."""

    def __init__(self):
        """Nothing has failed yet."""
        self.failed = 0

    def check(self, ok, text: str) -> bool:
        """ok True: PASS. False: FAIL. None: measured, no verdict."""
        print({True: "PASS", False: "FAIL", None: "----"}[ok], text)
        self.failed += ok is False
        return bool(ok)


def test_hello(link: Link, report: Report) -> None:
    """Fifty HELLOs, each answered by a right HELLO_ACK."""
    times, wrong = [], 0
    for _ in range(50):
        link.drain(0.002)
        t0 = link.port.now()
        link.send(HELLO)
        ack = link.wait(HELLO_ACK, 0.2)
        if ack is None:
            continue
        times.append(1000 * (ack[0] - t0))
        magic, _, buffer_bytes, rate = struct.unpack("<4sHII", ack[2])
        wrong += (magic, buffer_bytes, rate) != (b"SPZ1", BUFFER_BYTES, RATE)
    if report.check(len(times) == 50, f"hello: {len(times)}/50 answered within 200 ms"):
        report.check(None, f"hello: median {statistics.median(times):.1f} ms, slowest {max(times):.1f} ms")
    if times:
        report.check(wrong == 0, f"hello: {wrong} HELLO_ACKs with a wrong magic, buffer size or sample rate")


def status_gap_ok(gaps_ms: list) -> bool:
    """Whether these gaps between STATUS frames, in milliseconds, are good enough for a song.

    Credit travels in STATUS, so during a gap the App stops sending and the Playout buffer drains: the
    widest gap may take half of it. The mean, not the median, shows the pace, because USB hands over
    several frames at once.
    """
    half_buffer_ms = 1000 * BUFFER_BYTES / 2 / RATE / 2
    return statistics.mean(gaps_ms) <= 1.25 * STATUS_MS and max(gaps_ms) < half_buffer_ms


def test_status(link: Link, report: Report) -> None:
    """STATUS arrives by itself, evenly, for three seconds."""
    link.drain()
    end, times = link.port.now() + 3.0, []
    while link.port.now() < end:
        times += [t for t, kind, _ in link.receive() if kind == STATUS]
    gaps = [1000 * (b - a) for a, b in zip(times, times[1:])]
    if not report.check(len(gaps) > 0, f"status: {len(times)} STATUS frames in 3 s, about {3000 // STATUS_MS} expected"):
        return
    report.check(status_gap_ok(gaps), f"status: gap mean {statistics.mean(gaps):.1f} ms, widest {max(gaps):.1f} ms")


def test_noise(link: Link, report: Report) -> None:
    """A damaged frame is dropped, and the next good one is understood."""
    link.drain()
    broken = bytearray(frame(HELLO))
    broken[-1] ^= 0x01
    link.port.write(bytes(broken))
    report.check(link.wait(HELLO_ACK, 0.2) is None, "noise: a HELLO with a wrong CRC gets no answer")
    link.port.write(bytes(range(0x20, 0x60)))
    link.send(HELLO)
    report.check(link.wait(HELLO_ACK, 0.2) is not None, "noise: a good HELLO after 64 stray bytes is answered")


def test_cut(link: Link, report: Report) -> None:
    """The App vanishes in the middle of a PCM frame and comes back a second later."""
    link.drain()
    link.port.write(frame(PCM, bytes(MAX_PAYLOAD))[:100])
    link.port.pause(1.0)
    link.drain()
    # The App says HELLO once a second, so each one lost here is a second of waiting for the user.
    tries = 0
    answered = None
    while answered is None and tries < 200:
        link.send(HELLO)
        tries += 1
        answered = link.wait(HELLO_ACK, 0.03)
    report.check(answered is not None and tries <= 3, f"cut: after a PCM frame cut short, HELLO number {tries} is answered"
                 if answered else f"cut: after a PCM frame cut short, {tries} HELLOs get no answer")


def test_stop(link: Link, report: Report) -> None:
    """STOP during loading: idle at once, and no Credit left."""
    link.send(START, struct.pack("<IBBHIII", RATE, 16, 4, 0, RATE, 0, 0))
    link.drain(0.1)
    link.send(STOP)
    link.drain(0.05)
    frame_now = link.wait(STATUS, 0.2)
    if report.check(frame_now is not None, "stop: STATUS goes on after STOP"):
        s = status(frame_now[2])
        report.check(s["state"] == IDLE and s["credit"] == 0, f"stop: state {s['state']} (0 is idle), Credit {s['credit']}")


def song(seconds: float, tone: bool) -> bytes:
    """Mono s16le PCM: silence, or a 440 Hz tone with soft ends."""
    n = round(seconds * RATE)
    if not tone:
        return bytes(2 * n)
    fade = RATE // 20
    return struct.pack(f"<{n}h", *(round(26_000 * min(1, i / fade, (n - i) / fade) * math.sin(2 * math.pi * 440 * i / RATE))
                                   for i in range(n)))


def test_play(link: Link, report: Report, tone: bool = False) -> None:
    """A whole song under Credit: starts after 3 s, plays to its last sample, never runs dry."""
    seconds = 4.0
    pcm = song(seconds, tone)
    total, period = len(pcm) // 2, RATE // 2
    marks = list(range(0, total + period, period))
    link.drain()
    link.logs.clear()
    bad = link.bad
    link.send(START, struct.pack("<IBBHIII", RATE, 16, 4, 0, total, len(marks), 0))
    t0 = link.port.now()
    link.send(BEATS, struct.pack(f"<{len(marks)}I", *marks))

    sent = credit = 0
    first_play = done = last = None
    seen, stamps, back = [], [], 0
    limit = t0 + HOLD_S + seconds + 3.0
    while link.port.now() < limit and done is None:
        for t, kind, payload in link.receive():
            if kind != STATUS:
                continue
            s = status(payload)
            if s["state"] not in seen:
                seen.append(s["state"])
            credit = max(credit, s["credit"])
            back += last is not None and s["played"] < last["played"]
            last = s
            if s["state"] == PLAYING:
                first_play = first_play or t
                stamps.append((t, s["played"]))
            if s["state"] == DONE and first_play:
                done = t
        # Only what the Board has said it can hold, as the App does.
        while sent < len(pcm) and sent < credit:
            n = min(MAX_PAYLOAD, len(pcm) - sent, credit - sent)
            link.send(PCM, pcm[sent:sent + n])
            sent += n

    report.check(sent == len(pcm), f"play: {sent:,} of {len(pcm):,} PCM bytes sent under Credit")
    if not report.check(first_play is not None, "play: the song starts"):
        report.check(None, f"play: states seen {seen}, last STATUS {last}, log {link.logs}")
        return
    wait = first_play - t0
    report.check(HOLD_S <= wait <= HOLD_S + 0.5, f"play: sound {wait:.2f} s after START (N6: 3.0 to 3.5 s)")
    if report.check(done is not None, f"play: the song ends, Play position {last['played']:,} of {total:,}"):
        report.check(last["played"] == total, f"play: Play position ends at {last['played']:,} of {total:,}")
    report.check(last["underruns"] == 0, f"play: {last['underruns']} Underruns")
    report.check(back == 0, f"play: the Play position went back {back} times")
    report.check(link.bad == bad, f"play: {link.bad - bad} damaged frames from the Board")
    if len(stamps) > 10:
        (a, x), (b, y) = stamps[2], stamps[-3]
        speed = (y - x) / (b - a)
        report.check(abs(speed / RATE - 1) < 0.01, f"play: {speed:,.0f} samples/s on the PC's clock, {RATE:,} expected")
    report.check(None, f"play: Board's log {link.logs}")


def test_silence(link: Link, report: Report) -> None:
    """The App falls silent: back to Begin after 3 s, and a HELLO wakes the Board again."""
    link.send(HELLO)
    t0, heard = link.port.now(), None
    link.drain(0.2)
    link.logs.clear()
    while link.port.now() < t0 + BEGIN_AFTER_S + 1.0 and heard is None:
        link.receive()
        if any("Begin" in text for text in link.logs):
            heard = link.port.now() - t0
    report.check(heard is not None and abs(heard - BEGIN_AFTER_S) < 0.3,
                 f"silence: Begin after {heard:.1f} s without a frame" if heard else "silence: the Board never went back to Begin")
    link.send(HELLO)
    report.check(link.wait(HELLO_ACK, 0.2) is not None, "silence: a HELLO wakes the Board again")


TESTS = {"hello": test_hello, "status": test_status, "noise": test_noise, "stop": test_stop,
         "play": test_play, "silence": test_silence, "cut": test_cut}


def run(port, only: list, tone: bool) -> int:
    """Runs the chosen tests on a SerialPort or a SimulatedPort; returns the number of failures."""
    report, link = Report(), Link(port)
    try:
        link.send(STOP)
        link.drain(0.1)
        if link.wait(STATUS, 1.0) is None:
            report.check(False, "no STATUS within 1 s: does the kit run the live firmware?")
            return report.failed
        for name in only:
            if name == "play":
                test_play(link, report, tone)
            else:
                TESTS[name](link, report)
        link.send(STOP)
        link.drain(0.05)
    finally:
        port.close()
    return report.failed
