"""Build Spectrumz test samples (standard library + ffmpeg). Existing files are kept.

    python scripts/make_samples.py metronome               # L1: common and odd time signatures + beat truth
    python scripts/make_samples.py convert [--start 30]    # L2-L4: 45 s clips of source/ files
    python scripts/make_samples.py check                   # beat-onset shift of each L1 format
"""
import argparse
import math
import subprocess
import wave
from array import array
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SR = 44100
SECONDS = 45
LEAD_IN = 0.5

FORMATS = {
    "wav": ["-c:a", "pcm_s16le"],
    "mp3": ["-c:a", "libmp3lame", "-q:a", "2"],
    "flac": ["-c:a", "flac"],
    "ogg": ["-c:a", "libvorbis", "-q:a", "5"],
    "m4a": ["-c:a", "aac", "-b:a", "192k"],
}
SOURCE_TYPES = {".mp3", ".m4a", ".wav", ".flac", ".ogg", ".aac"}

# time signature, BPM of the felt beat, accent of each beat in one bar, ticks per beat
METERS = [
    ("2-4", 112, (1.0, 0.45), 1),
    ("3-4", 96, (1.0, 0.45, 0.45), 1),
    ("4-4", 120, (1.0, 0.45, 0.65, 0.45), 1),
    ("2-2", 92, (1.0, 0.55), 2),
    ("3-8", 150, (1.0, 0.45, 0.45), 1),
    ("6-8", 104, (1.0, 0.55), 3),
    # Odd meters: 5/4 is 1.60% of 114,000 Spotify tracks (Echo Nest time_signature 5)
    ("5-4", 108, (1.0, 0.45, 0.5, 0.82, 0.45), 1),           # 3+2, strong beats 1 and 4
    ("7-8", 168, (1.0, 0.45, 0.72, 0.45, 0.82, 0.45, 0.45), 1),  # 2+2+3, strong beats 1, 3 and 5
]

# hand-picked clip starts (seconds, on a downbeat); every other song starts at --start
CUTS = {}


def burst(buf, start, freq, amp, tau, freq_end=None):
    """Add one decaying sine; freq_end makes the pitch fall, like a kick drum."""
    phase = 0.0
    for i in range(int(4 * tau * SR)):
        if start + i >= len(buf):
            break
        t = i / SR
        f = freq if freq_end is None else freq_end + (freq - freq_end) * math.exp(-t / tau)
        phase += 2 * math.pi * f / SR
        attack = min(1.0, i / 44)  # 1 ms fade-in
        buf[start + i] += amp * attack * math.exp(-t / tau) * math.sin(phase)


def synth(bpm, accents, ticks):
    """Return (samples, truth); truth holds (seconds, beat number in the bar)."""
    buf = [0.0] * (SECONDS * SR)
    period = 60 / bpm
    truth = []
    k = 0
    while LEAD_IN + k * period < SECONDS - 0.25:
        t = LEAD_IN + k * period
        place = k % len(accents)
        level = accents[place]
        start = round(t * SR)
        burst(buf, start, 150, 0.7 * level, 0.06, freq_end=60)  # the App hears this
        burst(buf, start, 2000 if place == 0 else 1500, 0.2 * level, 0.008)  # ears hear this
        for sub in range(1, ticks):  # high only, so the App's 240 Hz low-pass drops it
            burst(buf, round((t + sub * period / ticks) * SR), 3000, 0.1, 0.006)
        truth.append((t, place + 1))
        k += 1
    return buf, truth


def ffmpeg(*args):
    subprocess.run(["ffmpeg", "-v", "error", *map(str, args)], check=True)


def transcode(src, level_dir, stem, formats, cut=(), filters=(), redo=False):
    for ext in formats:
        out = level_dir / ext / f"{stem}.{ext}"
        if out.exists() and not redo:
            continue
        out.parent.mkdir(parents=True, exist_ok=True)
        ffmpeg("-y", *cut, "-i", src, "-map", "0:a:0", *filters, *FORMATS[ext], out)


def metronome():
    level_dir = ROOT / "L1-metronome"
    (level_dir / "wav").mkdir(parents=True, exist_ok=True)
    (level_dir / "truth").mkdir(exist_ok=True)
    for sig, bpm, accents, ticks in METERS:
        stem = f"metro-{sig}-{bpm}bpm"
        samples, truth = synth(bpm, accents, ticks)
        master = level_dir / "wav" / f"{stem}.wav"
        if not master.exists():
            with wave.open(str(master), "wb") as w:
                w.setnchannels(1)
                w.setsampwidth(2)
                w.setframerate(SR)
                w.writeframes(array("h", (round(max(-1.0, min(1.0, x)) * 32767) for x in samples)).tobytes())
        lines = "".join(f"{t:.6f}\t{place}\n" for t, place in truth)
        (level_dir / "truth" / f"{stem}.beats").write_text(lines, encoding="ascii")
        transcode(master, level_dir, stem, [e for e in FORMATS if e != "wav"])
        print(f"{stem}: {len(truth)} beats")


def duration(path):
    out = subprocess.run(
        ["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", str(path)],
        check=True, capture_output=True, text=True,
    ).stdout
    return float(out)


def convert(start, seconds, redo=None):
    for name in ("L2-instrumental", "L3-vietsong", "L4-worldsong"):
        level_dir = ROOT / name
        (level_dir / "source").mkdir(parents=True, exist_ok=True)
        sources = sorted(p for p in (level_dir / "source").iterdir() if p.suffix.lower() in SOURCE_TYPES)
        for src in sources:
            at = CUTS.get(src.stem, min(start, max(0.0, duration(src) - seconds)))  # short songs start earlier
            fades = ()
            if src.stem in CUTS:  # a mid-song cut would click without them
                fades = ("-af", f"afade=t=in:d=0.005,afade=t=out:st={seconds - 0.03}:d=0.03")
            transcode(src, level_dir, src.stem, FORMATS, cut=("-ss", at, "-t", seconds),
                      filters=fades, redo=src.stem == redo)
        print(f"{name}: {len(sources)} source files")


def onset(path):
    """Seconds until the first sample above 5 % of full scale, as ffmpeg decodes it."""
    raw = subprocess.run(
        ["ffmpeg", "-v", "error", "-i", str(path), "-f", "s16le", "-ac", "1", "-ar", str(SR), "-"],
        check=True, capture_output=True,
    ).stdout
    return next(i for i, x in enumerate(array("h", raw)) if abs(x) > 1638) / SR


def check():
    level_dir = ROOT / "L1-metronome"
    for master in sorted((level_dir / "wav").glob("*.wav")):
        ref = onset(master)
        shifts = [f"{ext} {1000 * (onset(level_dir / ext / f'{master.stem}.{ext}') - ref):+.1f} ms"
                  for ext in FORMATS if ext != "wav"]
        print(f"{master.stem}: onset {ref:.3f} s | " + ", ".join(shifts))


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("command", choices=["metronome", "convert", "check"])
    ap.add_argument("--start", type=float, default=30.0, help="clip start in seconds (convert)")
    ap.add_argument("--seconds", type=float, default=SECONDS, help="clip length (convert)")
    ap.add_argument("--redo", metavar="STEM", help="rebuild one song's clips (convert)")
    args = ap.parse_args()
    if args.command == "metronome":
        metronome()
    elif args.command == "convert":
        convert(args.start, args.seconds, args.redo)
    else:
        check()
