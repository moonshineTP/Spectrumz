"""The kit's wiring: supply, serial port, I2C modules, SPI flash, and the speaker chain on PA5.

kit.py wiring runs it. It loads wiring_probe.c into SRAM through the ST-LINK, so the firmware in Flash
stays, and resets the kit into that firmware at the end.
"""
import ctypes
import re
import struct
import subprocess
import time
from pathlib import Path

from link import Report, SerialPort

HERE = Path(__file__).resolve().parent
OUT = HERE / "build"
CMSIS = HERE.parent / "port/board/Drivers/CMSIS"
RESULTS = 0x20018000
MAGIC = 0x31425057
CAPACITOR, TONE = 1, 2
CURVE, SCANS = 48, 40
MODULES = ("speaker", "rtc", "eeprom", "flash")  # what may be wired to the kit

# The kit's 5V pin may give 100 mA (UM1670, 7.4). With a PAM8403 at full gain (24 dB, 16 mA at rest,
# 83 % efficient) and a 4 ohm speaker that is a sine of 148 DAC codes; 8 ohm allows 214.
MAX_CODES = 148

# (name, count) in the order of results_t
FIELDS = [("magic", 1), ("finished", 1), ("crystal_ok", 1), ("vdda_mv", 1), ("pa5_idle_mv", 1), ("pa5_high_mv", 1), ("pa5_low_mv", 1), ("i2c_acks", 128),
          ("rtc_reads", 1), ("rtc_bad", 1), ("rtc_five_s_us", 1), ("rtc", 7), ("eeprom_reads", 1), ("eeprom_bad", 1),
          ("flash_id_up", 1), ("flash_id_down", 1), ("uart_bytes", 1), ("command", 1), ("tone_codes", 1),
          ("tone_hz", 1), ("tone_ms", 1), ("commands_done", 1), ("step_base", 1), ("step_us", CURVE),
          ("step_mv16", CURVE), ("tone_low_mv", 1), ("tone_high_mv", 1), ("tone_vdda_mv", 1)]
WORDS = sum(n for _, n in FIELDS)


def address(field: str) -> int:
    """Where a field of the results lies in SRAM."""
    names = [n for n, _ in FIELDS]
    return RESULTS + 4 * sum(n for _, n in FIELDS[:names.index(field)])


def decode(raw: bytes) -> dict:
    """The results by name; single values as numbers."""
    words, at, out = struct.unpack(f"<{WORDS}I", raw), 0, {}
    for name, n in FIELDS:
        out[name] = words[at] if n == 1 else words[at:at + n]
        at += n
    return out


# ---------------------------------------------------------------- the kit

def short(path: Path) -> str:
    """The 8.3 form of a path: the programmer cannot open one with Vietnamese letters."""
    buffer = ctypes.create_unicode_buffer(260)
    ctypes.windll.kernel32.GetShortPathNameW(str(path), buffer, 260)
    return buffer.value or str(path)


class Kit:
    """The kit through STM32CubeIDE's own compiler and programmer."""

    def __init__(self, ide: Path):
        """Finds the tools below the IDE's folder."""
        def tool(name: str) -> str:
            found = sorted([*ide.glob(f"plugins/{name}"), *ide.glob(f"STM32CubeIDE/plugins/{name}")])
            if not found:
                raise SystemExit(f"{name} not found below {ide}: pass --ide")
            return str(found[-1])
        self.gcc = tool("*gnu-tools-for-stm32*/tools/bin/arm-none-eabi-gcc.exe")
        self.objcopy = tool("*gnu-tools-for-stm32*/tools/bin/arm-none-eabi-objcopy.exe")
        self.programmer = tool("*cubeprogrammer*/tools/bin/STM32_Programmer_CLI.exe")

    def build(self) -> None:
        """Compiles the probe into build/wiring_probe.bin."""
        OUT.mkdir(exist_ok=True)
        for cmd in ([self.gcc, "-mcpu=cortex-m4", "-mthumb", "-mfpu=fpv4-sp-d16", "-mfloat-abi=hard", "-std=c11", "-O2",
                     "-Wall", "-Wextra", "-Werror", "-ffreestanding", "-nostartfiles", "--specs=nano.specs", "--specs=nosys.specs",
                     "-DSTM32F429xx", f"-I{CMSIS / 'Include'}", f"-I{CMSIS / 'Device/ST/STM32F4xx/Include'}",
                     "wiring_probe.c", "-T", "wiring_probe.ld", "-o", "build/wiring_probe.elf"],
                    [self.objcopy, "-O", "binary", "-j", ".vectors", "-j", ".text", "build/wiring_probe.elf", "build/wiring_probe.bin"]):
            r = subprocess.run(cmd, cwd=HERE, capture_output=True, text=True, errors="replace")
            if r.returncode:
                raise SystemExit(r.stderr)

    def swd(self, *args: str) -> str:
        """One session of the programmer, run to its end: cut short, it can hang the ST-LINK."""
        r = subprocess.run([self.programmer, "-c", "port=SWD", *args], capture_output=True, text=True, errors="replace")
        text = re.sub(r"\x1b\[[0-9;]*m", "", r.stdout)
        errors = [line for line in text.splitlines() if "Error" in line]
        if errors:
            raise SystemExit("ST-LINK: " + " | ".join(errors))
        return text

    def start(self) -> None:
        """Loads and starts the probe. One session: between two, the chip would restart from Flash."""
        image = OUT / "wiring_probe.bin"
        stack, entry = struct.unpack("<II", image.read_bytes()[:8])
        self.swd("mode=UR", "reset=HWrst", "-halt", "-w", short(image), "0x20000000",
                 "-coreReg", f"MSP={stack:#x}", f"PC={entry & ~1:#x}", "XPSR=0x01000000", "-run")

    def read(self) -> dict:
        """The results, while the probe runs on."""
        dump = OUT / "results.bin"
        dump.write_bytes(b"")
        self.swd("mode=HOTPLUG", "-u", hex(RESULTS), str(4 * WORDS), short(dump))
        return decode(dump.read_bytes())

    def wait(self, field: str, value: int, seconds: float) -> dict:
        """Reads until a field reaches value."""
        end = time.monotonic() + seconds
        while True:
            r = self.read()
            if r["magic"] == MAGIC and r[field] >= value:
                return r
            if time.monotonic() > end:
                raise SystemExit(f"the probe did not get to {field} = {value} within {seconds:.0f} s")
            time.sleep(0.5)

    def ask(self, command: int, done: int, seconds: float) -> dict:
        """Sends a command and waits for the probe to finish it."""
        self.swd("mode=HOTPLUG", "-w32", hex(address("command")), hex(command))
        return self.wait("commands_done", done, seconds)

    def reset(self) -> None:
        """Back into the firmware in Flash."""
        self.swd("mode=UR", "reset=HWrst", "-hardRst")


# ---------------------------------------------------------------- what the numbers mean

def missing(report: Report, wanted: bool, text: str) -> None:
    """A module that is not there: a failure only when it was expected."""
    report.check(False if wanted else None, text)


def judge_kit(r: dict, report: Report) -> None:
    """The kit by itself."""
    report.check(2_800 <= r["vdda_mv"] <= 3_100, f"supply: {r['vdda_mv']:,} mV on the kit's 3 V")
    report.check(r["crystal_ok"] == 1, "crystal: the 8 MHz crystal runs" if r["crystal_ok"] else "crystal: the 8 MHz crystal does not start")


def judge_i2c(r: dict, report: Report, expect: list) -> None:
    """The bus, by the touch chip that is always there; then the RTC and the EEPROM."""
    acks = r["i2c_acks"]
    bus = report.check(acks[0x41] == SCANS, f"I2C bus: the kit's touch chip 0x41 answers {acks[0x41]}/{SCANS} scans")
    others = [f"{a:#04x}" for a, n in enumerate(acks) if n and a != 0x41]
    report.check(None, f"I2C bus: other addresses that answer: {', '.join(others) or 'none'}")
    if not bus:
        report.check(None, "I2C bus: without 0x41, a missing module proves nothing")
        return
    if not acks[0x68]:
        missing(report, "rtc" in expect, "RTC: nothing answers at 0x68")
    else:
        report.check(acks[0x68] == SCANS and r["rtc_bad"] == 0,
                     f"RTC: answers {acks[0x68]}/{SCANS} scans, {r['rtc_bad']} bad reads of {r['rtc_reads']}")
        s, m, h, _, day, month, year = r["rtc"]
        report.check(None, f"RTC: says {day & 0x3F:02x}-{month & 0x1F:02x}-20{year:02x} {h & 0x3F:02x}:{m & 0x7F:02x}:{s & 0x7F:02x}")
        five = r["rtc_five_s_us"]
        if five:
            report.check(abs(five / 5e6 - 1) < 0.001, f"RTC: five of its seconds last {five / 1e6:.4f} s")
        else:
            report.check(False, "RTC: the clock stands still" + (": it was never set" if s & 0x80 else ""))
    eeproms = [a for a in range(0x50, 0x58) if acks[a]]
    if not eeproms:
        missing(report, "eeprom" in expect, "EEPROM: nothing answers at 0x50 to 0x57")
    else:
        report.check(acks[eeproms[0]] == SCANS and r["eeprom_bad"] == 0,
                     f"EEPROM: {eeproms[0]:#04x} answers {acks[eeproms[0]]}/{SCANS} scans, {r['eeprom_bad']} bad reads of {r['eeprom_reads']}")


def judge_flash(r: dict, report: Report, expect: list) -> None:
    """The SPI flash: a real id does not depend on the pull."""
    up, down = r["flash_id_up"], r["flash_id_down"]
    if up == down and up not in (0, 0xFFFFFF):
        report.check(True, f"flash: JEDEC id {up:06X}" + (f", {2 ** (up & 0xFF) / 2 ** 20:g} MB" if 16 <= up & 0xFF <= 28 else ""))
    else:
        missing(report, "flash" in expect, f"flash: no JEDEC id on PE2, PE4, PE5, PE6 (read {up:06X} and {down:06X})")


def amplifier_there(r: dict) -> bool:
    """Whether something drains PA5: an open pin keeps its charge for a millisecond."""
    return r["pa5_high_mv"] < 1_000


def capacitor(r: dict) -> tuple:
    """From the recorded step: (seen or not, what was measured)."""
    curve = [m / 16 for m in r["step_mv16"]]
    early, late = sum(curve[2:8]) / 6, sum(curve[-4:]) / 4
    return late - early > 0.01 * late, f"PA5 at {early:.1f} mV after 0.1 ms, {late:.1f} mV after 1 s"


def test_speaker(kit: Kit, r: dict, report: Report, expect: list, tone: bool) -> None:
    """The amplifier on PA5: there, with a capacitor in its input, and then heard."""
    if not amplifier_there(r):
        missing(report, "speaker" in expect, f"speaker: nothing on PA5 (P2-21), it keeps {r['pa5_high_mv']:,} mV. "
                                             "Check the signal wire and the amplifier's GND")
        return
    report.check(True, f"speaker: an amplifier is on PA5, it drains the pin to {r['pa5_high_mv']} mV")
    if not report.check(r["pa5_idle_mv"] < 50, f"speaker: {r['pa5_idle_mv']} mV on PA5 at rest; more than 50 means no capacitor in the input"):
        return
    r = kit.ask(CAPACITOR, 1, 10)
    seen, text = capacitor(r)
    if not report.check(seen, f"speaker: capacitor in the input, {text}"):
        report.check(None, "speaker: with the volume knob near zero the capacitor cannot be seen: turn it to the middle and measure again")
        return
    if not tone:
        return
    kit.swd("mode=HOTPLUG", "-w32", hex(address("tone_codes")), hex(MAX_CODES * 2 // 3), hex(440), hex(1000))
    r = kit.ask(TONE, 2, 15)
    swing, wanted = r["tone_high_mv"] - r["tone_low_mv"], 2 * (MAX_CODES * 2 // 3) * r["vdda_mv"] / 4095
    report.check(abs(swing / wanted - 1) < 0.15, f"speaker: 440 Hz for 1 s, {swing} mV peak to peak on PA5, {wanted:.0f} expected")
    report.check(r["vdda_mv"] - r["tone_vdda_mv"] < 50, f"speaker: the supply went from {r['vdda_mv']:,} to {r['tone_vdda_mv']:,} mV meanwhile")
    report.check(None, "speaker: did you hear it?")


def test_uart(port_name: str, report: Report) -> None:
    """32 KB through the ST-LINK's serial port and back, at the Link's speed."""
    port = SerialPort(port_name)
    try:
        sent, back = bytes(i * 7 & 0xFF for i in range(512)), 0
        for _ in range(64):
            port.write(sent)
            got, end = b"", port.now() + 0.5
            while len(got) < len(sent) and port.now() < end:
                got += port.read()
            back += sum(a ^ 0x20 == b for a, b in zip(sent, got))
        report.check(back == 64 * 512, f"UART: {back:,}/{64 * 512:,} bytes came back right from {port_name} at 921,600 baud")
    finally:
        port.close()


def run(kit: Kit, port_name: str, expect: list, tone: bool) -> int:
    """Measures, judges, and gives the kit back; returns the number of failures."""
    kit.build()
    report = Report()
    try:
        kit.start()
        r = kit.wait("finished", 1, 25)
        judge_kit(r, report)
        test_uart(port_name, report)
        judge_i2c(r, report, expect)
        judge_flash(r, report, expect)
        test_speaker(kit, r, report, expect, tone)
    finally:
        kit.reset()
    return report.failed
