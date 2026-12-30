"""Grade the UC1 scenarios K1-K8 on the kit demo firmware in Renode, without a window.

Usage:
    python Sim/tools/run_uc1.py [--demo Src/port/metronome] [--only K1,K7] [--out DIR]

Needs Renode 1.17 (--renode or the RENODE variable). The demo is built first with its
build.py when CUBE_F4_DIR and CUBEIDE_DIR are set, else the ELFs already built are used.
Every scenario is a list of monitor commands in virtual time, so a run repeats exactly. The
numbers come from demo_stats in the firmware's RAM, the pictures from the LTDC frame buffer;
both are written under --out. Exits 1 if any check fails.
"""
import argparse
import ctypes
import os
import shutil
import struct
import subprocess
import sys
import zlib
from pathlib import Path

from fb_to_png import chunk

ROOT = Path(__file__).resolve().parents[2]
PLATFORM = ROOT / "Sim/renode/uc1.resc"
W, H = 240, 320
L1CFBAR = 0x400168AC        # the frame on the panel: LTDC layer 1 buffer address
CLOCKWISE = 1               # RateZ sign for a turn clockwise as the viewer sees it (l3gd20.cs)
ROUND_MS, DANCE_MS = 22600, 12000  # one song from Ready to the end of its Outro; the Dance alone (demo.h)
OUTRO_MS = 3600             # SCENE_OUTRO_MS (scene.h)
SNOW, HOLLY = 0xFBF8F1, 0xFF6B6B  # show_palette (show.c), RGB888

# demo_stats (main.c), 32-bit words in declaration order: magic, one TEMPO block per song,
# the two PART arrays, then INPUT. The number of songs follows from the symbol's size.
TEMPO = ("bpm", "dances", "ms", "flips", "missed", "worst_gap_ms")
PART = ("begin", "ready", "hole", "dance", "outro", "opening")
INPUT = ("gyro_id", "gyro_ready", "mdeg", "max_mdeg", "lean", "worst_input_ms", "presses",
         "pauses", "resumes", "paused", "worst_press_ms", "stalled", "gyro_reads")


def short(path: Path) -> str:
    """The 8.3 form of an existing path: Renode splits @paths at spaces."""
    if os.name == "nt":
        buf = ctypes.create_unicode_buffer(1024)
        if ctypes.windll.kernel32.GetShortPathNameW(str(path), buf, len(buf)):
            return buf.value.replace("\\", "/")
    return path.as_posix()


def symbol(elf: Path, name: str) -> tuple:
    """(address, size) of a symbol, read from the ELF32 symbol table."""
    data = elf.read_bytes()
    shoff, = struct.unpack_from("<I", data, 32)
    entsize, count = struct.unpack_from("<HH", data, 46)
    sections = [struct.unpack_from("<10I", data, shoff + i * entsize) for i in range(count)]
    for s in sections:
        if s[1] != 2:  # SHT_SYMTAB
            continue
        strings = sections[s[6]][4]
        for off in range(s[4], s[4] + s[5], 16):
            st_name, value, size = struct.unpack_from("<III", data, off)
            end = data.index(b"\0", strings + st_name)
            if data[strings + st_name:end].decode() == name:
                return value, size
    sys.exit(f"{elf.name} has no symbol {name}")


def signed(v: int) -> int:
    """A 32-bit word as int32."""
    return v - (1 << 32) if v & 0x80000000 else v


def songs_in(words: int) -> int:
    """How many songs a demo_stats of this many words holds; stops on any other layout."""
    songs, rest = divmod(words - 1 - 2 * len(PART) - len(INPUT), len(TEMPO))
    if rest or songs < 1:
        sys.exit(f"demo_stats is {4 * words} B, not the layout this script reads: update its field lists")
    return songs


def decode(words: list) -> dict:
    """demo_stats by field name."""
    it = iter(words)
    take = lambda names: {name: next(it) for name in names}
    s = {"magic": next(it)}
    s["tempo"] = [take(TEMPO) for _ in range(songs_in(len(words)))]
    s["frames"] = take(PART)
    take(PART)  # worst drawing times, not graded here
    s.update(take(INPUT))
    for key in ("mdeg", "max_mdeg", "lean"):
        s[key] = signed(s[key])
    return s


class Script:
    """One scenario as monitor commands; time is virtual, in milliseconds since power-on."""

    def __init__(self, out: Path, tag: str, elf: Path):
        """Loads the platform and the firmware, at time 0."""
        self.out, self.tag, self.elf = out, tag, elf
        self.t = 0
        self.shots = []
        self.stats_at, size = symbol(elf, "demo_stats")
        self.words = size // 4
        self.songs = songs_in(self.words)
        self.lines = [f"$bin=@{short(elf)}", f"include @{short(PLATFORM)}", "logLevel 3",
                      'python "import System"',
                      'python "machine = list(emulationManager.CurrentEmulation.Machines)[0]"',
                      'python "bus = machine.SystemBus"']

    def at(self, ms: int) -> None:
        """Runs the Board up to time ms, at most a second at a time."""
        while self.t < ms:
            step = min(ms - self.t, 1000)
            self.lines.append(f'emulation RunFor "00:00:{step / 1000:06.3f}"')
            self.t += step

    def after(self, ms: int) -> None:
        """Runs the Board for ms more."""
        self.at(self.t + ms)

    def button(self, down: bool) -> None:
        """The raw level of the USER button, from now on."""
        self.lines.append(f"sysbus.gpioPortA.UserButton {'Press' if down else 'Release'}")

    def press(self, hold: int = 100) -> None:
        """One clean press."""
        self.button(True)
        self.after(hold)
        self.button(False)

    def bounce(self, down: bool) -> None:
        """Three 2 ms bounces, ending on the given level."""
        for _ in range(3):
            self.button(down)
            self.after(2)
            self.button(not down)
            self.after(2)
        self.button(down)

    def gyro(self, prop: str, value: int) -> None:
        """Sets a property of the gyroscope model, such as RateZ or Noise, in mdps."""
        self.lines.append(f"sysbus.spi5.gyro {prop} {value}")

    def turn(self, deg_per_s: float) -> None:
        """Turns the kit, positive clockwise as the viewer sees it."""
        self.gyro("RateZ", round(CLOCKWISE * deg_per_s * 1000))

    def sample(self, label: str) -> None:
        """Prints demo_stats, tagged, at this time."""
        self.lines.append(f'python "print(\'S {label} \' + \' \'.join(str(bus.ReadDoubleWord({self.stats_at} + 4 * i)) '
                          f'for i in range({self.words})))"')

    def high_pass(self) -> None:
        """Prints whether the gyroscope's high-pass filter is on."""
        self.lines.append('python "print(\'HPF \' + str(machine[\'sysbus.spi5.gyro\'].HighPassEnabled))"')

    def shot(self, name: str) -> None:
        """Saves the frame on the panel now, later converted to PNG."""
        path = self.out / f"{self.tag}_{name}.bin"
        path.unlink(missing_ok=True)  # an old dump must not pass for this run's
        self.shots.append(path)
        self.lines.append(f'python "System.IO.File.WriteAllBytes(\'{short(self.out)}/{path.name}\', '
                          f'bus.ReadBytes(bus.ReadDoubleWord({L1CFBAR}), {2 * W * H}))"')

    def run(self, renode: str) -> dict:
        """Runs Renode over the commands; returns samples by label, and 'HPF' when printed."""
        resc = self.out / f"{self.tag}.resc"
        resc.write_text("\n".join(self.lines + ["quit"]) + "\n", encoding="ascii")
        # Renode unpacks and loads a native library under TEMP, which fails when the path has
        # non-ASCII letters; .NET widens 8.3 names again, so TEMP has to be elsewhere then
        temp = self.out if str(self.out).isascii() else Path.home() / ".tmp/renode-uc1"
        temp.mkdir(parents=True, exist_ok=True)
        env = dict(os.environ, TEMP=str(temp), TMP=str(temp))
        r = subprocess.run([renode, "--console", "--disable-gui", "--plain", "--config", str(temp / "config"),
                            "-e", f"include @{short(resc)}"], capture_output=True, text=True, errors="replace",
                           env=env, cwd=temp, timeout=900)
        (self.out / f"{self.tag}.log").write_text(r.stdout + r.stderr, encoding="utf-8")
        found = {}
        for line in r.stdout.splitlines():
            parts = line.split()
            if len(parts) == self.words + 2 and parts[0] == "S":
                found[parts[1]] = decode([int(v) for v in parts[2:]])
            elif len(parts) == 2 and parts[0] == "HPF":
                found["HPF"] = parts[1] == "True"
        for raw in self.shots:
            if raw.exists():
                to_png(raw)
        return found


def to_png(raw: Path) -> None:
    """Turns one RGB565 dump into a PNG beside it."""
    data = raw.read_bytes()
    rows = bytearray()
    for y in range(H):
        rows.append(0)  # PNG filter type: none
        for v, in struct.iter_unpack("<H", data[2 * W * y:2 * W * (y + 1)]):
            rows += bytes(((v >> 8) & 0xF8, (v >> 3) & 0xFC, (v << 3) & 0xF8))
    raw.with_suffix(".png").write_bytes(
        b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b""))


def edges(raw: Path) -> list:
    """The four leftmost and rightmost pixels of every row of a dump."""
    data = raw.read_bytes()
    return [data[2 * W * y:2 * W * y + 8] + data[2 * W * (y + 1) - 8:2 * W * (y + 1)] for y in range(H)]


def count(raw: Path, rgb: int, top: int, bottom: int) -> int:
    """How many pixels of a dump's rows top..bottom - 1 have this colour."""
    want = struct.pack("<H", (rgb >> 8 & 0xF800) | (rgb >> 5 & 0x07E0) | (rgb >> 3 & 0x001F))
    data = raw.read_bytes()[2 * W * top:2 * W * bottom]
    return sum(data[i:i + 2] == want for i in range(0, len(data), 2))


def songs_clean(stats: dict) -> tuple:
    """(ok, detail): every finished song showed all its Flips."""
    done = [t for t in stats["tempo"] if t["dances"]]
    missed = sum(t["missed"] for t in done)
    return bool(done) and missed == 0, f"{sum(t['dances'] for t in done)} songs finished, {missed} Flips missed"


# ------------------------------------------------------------------ scenarios
# Each takes a Script for its build, plays it, and returns (check, passed, detail) rows.


def k1(s: Script, renode: str) -> list:
    """Untouched: Begin 6 s, Ready 4 s, Hole 3 s, then Dance; every song's Dance in turn."""
    shots = {8000: "ready", 11500: "hole", **{18000 + ROUND_MS * k: f"dance{k + 1}" for k in range(s.songs)}}
    # Watch the Scenes change every 100 ms, and take one picture of each Scene and Dance
    for ms in sorted({*range(5000, 14600, 100), *shots, 7000 + ROUND_MS * s.songs}):
        s.at(ms)
        if ms < 14600:
            s.sample(f"t{ms}")
        if ms in shots:
            s.shot(shots[ms])
    s.sample("end")
    got = s.run(renode)
    first = lambda part: next((ms for ms in range(5000, 14600, 100) if got[f"t{ms}"]["frames"][part]), 0)
    ready, hole, opening = first("ready"), first("hole"), first("opening")
    end = got["end"]
    rows = [("Begin lasts 6 s", 5900 <= ready <= 6700, f"Ready first drawn at {ready} ms"),
            ("Ready lasts 4 s", 3800 <= hole - ready <= 4200, f"Hole {hole - ready} ms later"),
            ("Hole lasts 3 s", 2800 <= opening - hole <= 3200, f"Dance {opening - hole} ms later"),
            ("every song danced", all(t["dances"] for t in end["tempo"]),
             " ".join(f"{t['bpm']}bpm x{t['dances']}" for t in end["tempo"]))]
    return rows + [("no Flip missed", *songs_clean(end))]


def k2(s: Script, renode: str) -> list:
    """20 presses with bounce: 10 pauses and 10 resumes, each within 100 ms, the song unbroken."""
    s.at(16000)
    for i in range(20):
        contact = s.t
        s.bounce(True)
        s.at(contact + 100)
        s.sample(f"p{i}")
        s.bounce(False)
        s.after(400)
    s.after(26000)
    s.sample("end")
    got = s.run(renode)
    late = [i + 1 for i in range(20) if got[f"p{i}"]["pauses"] + got[f"p{i}"]["resumes"] != i + 1]
    end = got["end"]
    return [("10 pauses, 10 resumes", (end["pauses"], end["resumes"]) == (10, 10),
             f"{end['pauses']} pauses, {end['resumes']} resumes, {end['presses']} presses"),
            ("each acted within 100 ms", not late and end["worst_press_ms"] <= 100,
             f"worst {end['worst_press_ms']} ms, late presses {late}"),
            ("Play position never jumps", *songs_clean(end))]


def k3(s: Script, renode: str) -> list:
    """Clockwise at 90 deg/s for a third of a second: about 28 degrees, leaning right, startled."""
    s.at(16000)
    s.high_pass()
    s.turn(90)
    s.after(333)
    s.turn(0)
    s.after(40)
    s.sample("turned")
    s.shot("turned")
    s.after(300)
    s.sample("end")
    got = s.run(renode)
    a, end = got["turned"], got["end"]
    return [("gyroscope found and zeroed", a["gyro_id"] == 0xD4 and a["gyro_ready"] == 1,
             f"id 0x{a['gyro_id']:02X}, ready {a['gyro_ready']}"),
            ("high-pass filter off", got.get("HPF") is False, f"HighPassEnabled = {got.get('HPF')}"),
            ("27 to 30 degrees", 27000 <= a["mdeg"] <= 30000, f"{a['mdeg'] / 1000:.1f} deg"),
            ("cat leans right", a["lean"] > 0, f"{a['lean']} px"),
            ("past the 20 degree startle", a["mdeg"] >= 20000, f"{a['mdeg'] / 1000:.1f} deg"),
            ("panel within 100 ms", 0 < end["worst_input_ms"] <= 100, f"worst {end['worst_input_ms']} ms")]


def k4(s: Script, renode: str) -> list:
    """The same anticlockwise; then past 30 degrees: it stops there, the cat stays on screen."""
    s.at(16000)
    s.turn(-90)
    s.after(333)
    s.turn(0)
    s.after(40)
    s.sample("left")
    s.shot("left")
    # Settle, pause so only the lean can change the picture, then turn hard
    s.after(12000)
    s.press()
    s.after(50)
    s.shot("upright")
    s.turn(-180)
    s.after(400)
    s.sample("hard")
    s.shot("hard")
    s.turn(0)
    got = s.run(renode)
    a, b = got["left"], got["hard"]
    same = edges(s.out / "K4_upright.bin") == edges(s.out / "K4_hard.bin")
    return [("-27 to -30 degrees", -30000 <= a["mdeg"] <= -27000, f"{a['mdeg'] / 1000:.1f} deg"),
            ("cat leans left", a["lean"] < 0, f"{a['lean']} px"),
            ("stops at 30 degrees", b["mdeg"] == -30000 and b["max_mdeg"] == 30000,
             f"{b['mdeg'] / 1000:.1f} deg, max {b['max_mdeg'] / 1000:.1f}"),
            ("cat stays on screen", same, "screen edges unchanged" if same else "the lean reached an edge")]


def k5(s: Script, renode: str) -> list:
    """Still for 60 s with a zero offset and noise: the cat stays upright."""
    s.gyro("RateZ", 1500)
    s.gyro("Noise", 1000)
    s.at(2000)
    s.sample("start")
    s.at(62000)
    s.sample("end")
    s.shot("end")
    got = s.run(renode)
    a = got["end"]
    # A rate between two times, so boot does not count; Renode's TIM3 reads about 1 % above 100 Hz
    hz = (a["gyro_reads"] - got["start"]["gyro_reads"]) / 60
    return [("zeroed, read at 100 Hz", a["gyro_ready"] == 1 and 98 <= hz <= 102, f"{hz:.1f} reads a second"),
            ("lean stays 0 px", a["lean"] == 0 and abs(a["max_mdeg"]) < 500,
             f"lean {a['lean']} px, max {a['max_mdeg'] / 1000:.3f} deg")]


def k6(s: Script, renode: str) -> list:
    """Tilting to and fro through every song of the measuring build: none of 6 Flips a second lost."""
    s.at(14000)
    # The first Dance opens at about 13 s; a swing every 500 ms until the last song has ended
    for i in range((s.songs * DANCE_MS + 2000) // 500):
        s.turn(60 if i % 2 == 0 else -60)
        s.after(500)
    s.turn(0)
    s.sample("end")
    s.shot("end")
    a = s.run(renode)["end"]
    rates = [t["flips"] * 1000 / t["ms"] if t["ms"] else 0 for t in a["tempo"]]
    return [("the tilt was drawn", a["max_mdeg"] >= 10000 and a["worst_input_ms"] > 0,
             f"max {a['max_mdeg'] / 1000:.1f} deg, worst {a['worst_input_ms']} ms"),
            ("at least 6 Flips a second in every song", all(r >= 6 for r in rates),
             " ".join(f"{t['bpm']}bpm {r:.2f}/s" for t, r in zip(a["tempo"], rates))),
            ("no Flip missed", *songs_clean(a))]


def k7(s: Script, renode: str) -> list:
    """Pause in Dance: calm and unchanged at 0.9 s, glaring at 1.3 s, then on from the same beat."""
    s.at(16000)
    contact = s.t
    s.press()
    for name, ms in (("held", 150), ("calm", 900), ("glare", 1300)):
        s.at(contact + ms)
        s.sample(name)
        s.shot(name)
    s.at(contact + 2000)
    s.press()
    s.after(100)
    s.sample("on")
    s.after(26000)
    s.sample("end")
    got = s.run(renode)
    frame = lambda n: (s.out / f"K7_{n}.bin").read_bytes()
    return [("calm at 0.9 s", got["calm"]["stalled"] == 0 and frame("calm") == frame("held"),
             f"stalled {got['calm']['stalled']}, picture {'held' if frame('calm') == frame('held') else 'changed'}"),
            ("glaring at 1.3 s", got["glare"]["stalled"] == 1 and frame("glare") != frame("calm"),
             f"stalled {got['glare']['stalled']}"),
            ("plays on again", got["on"]["paused"] == 0 and got["on"]["stalled"] == 0,
             f"paused {got['on']['paused']}, stalled {got['on']['stalled']}"),
            ("from the same beat", *songs_clean(got["end"]))]


def k8(s: Script, renode: str) -> list:
    """The end of the first song: the nap on the Dance stage, a ring with the Song tag, then Ready."""
    s.at(24000)
    times = range(24000, 31000, 100)
    for ms in times:
        s.at(ms)
        s.sample(f"t{ms}")
        if ms >= 25000:
            s.shot(f"{ms}")
    got = s.run(renode)
    frames = lambda part, ms: got[f"t{ms}"]["frames"][part]
    # The Outro and the second Ready begin at the first sample that counts a new frame of theirs
    outro = next((ms for ms in times if frames("outro", ms)), 0)
    ready = next((ms for ms in times if frames("ready", ms) > frames("ready", 24000)), 0)
    if not outro or not ready:
        return [("the Outro came and went", False, f"Outro at {outro} ms, Ready at {ready} ms")]
    shot = lambda ms: s.out / f"K8_{ms}.bin"
    # 1.5 s in: asleep under Holly z's; 3.3 s in: the ring, the tag in Snow above it
    nap, ring = shot(outro + 1500), shot(outro + 3300)
    # The head is white too, so the title is looked for in its rows above the head: 46 to 61
    z, title, tag = count(nap, HOLLY, 0, 80), count(nap, SNOW, 0, 62), count(ring, SNOW, 56, 100)
    return [("Outro lasts 3.6 s", abs(ready - outro - OUTRO_MS) <= 100, f"Ready {ready - outro} ms after it began"),
            ("asleep, no title on the stage", z > 0 and title == 0, f"{z} px of z's, {title} px of a title"),
            ("the ring carries the Song tag", tag > 30, f"{tag} px of Snow above the ring"),
            ("no Flip missed", *songs_clean(got[f"t{times[-1]}"]))]


# The build each scenario runs on: build.py options
SCENARIOS = {"K1": (k1, ()), "K2": (k2, ("hold_dance",)), "K3": (k3, ("hold_dance",)),
             "K4": (k4, ("hold_dance",)), "K5": (k5, ("hold_dance",)),
             "K6": (k6, ("measure", "hold_dance")), "K7": (k7, ("hold_dance",)), "K8": (k8, ())}


def elf_for(demo: Path, options: tuple) -> Path:
    """Builds one variant of the demo when the toolchain is known; returns its ELF."""
    elf = demo / "build" / ("_".join(["metronome", *options]) + ".elf")
    if os.environ.get("CUBE_F4_DIR") and os.environ.get("CUBEIDE_DIR"):
        flags = [f"--{o.replace('_', '-')}" for o in options]
        r = subprocess.run([sys.executable, str(demo / "build.py"), *flags], capture_output=True, text=True)
        if r.returncode:
            sys.exit(r.stdout + r.stderr)
    if not elf.exists():
        sys.exit(f"{elf} is missing: set CUBE_F4_DIR and CUBEIDE_DIR, or build it with build.py")
    return elf


def main() -> int:
    """Builds, runs the chosen scenarios one after the other, prints and grades them."""
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--demo", default=ROOT / "Src/port/metronome", type=Path, help="the demo's folder")
    ap.add_argument("--only", default=",".join(SCENARIOS), help="scenarios, comma separated")
    ap.add_argument("--out", default=ROOT / "tmp/uc1", type=Path, help="frames and logs")
    ap.add_argument("--renode", default=os.environ.get("RENODE") or shutil.which("renode"))
    a = ap.parse_args()
    if not a.renode:
        ap.error("give --renode, or set RENODE to renode.exe")
    a.out.mkdir(parents=True, exist_ok=True)
    out = a.out.resolve()
    # The repo's path holds Vietnamese letters, which the Windows console codec rejects
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    failed = 0
    built = {}
    for name in a.only.upper().split(","):
        scenario, options = SCENARIOS[name]
        if options not in built:
            built[options] = elf_for(a.demo.resolve(), options)
        script = Script(out, name, built[options])
        try:
            rows = scenario(script, a.renode)
        except (KeyError, FileNotFoundError) as e:
            rows = [("ran to the end", False, f"no {e} in {name}.log")]
        for check, ok, detail in rows:
            print(f"{name} {'PASS' if ok else 'FAIL'}  {check}: {detail}", flush=True)
            failed += not ok
    print(f"{'FAIL' if failed else 'PASS'}: {failed} check(s) failed; frames in {out}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
