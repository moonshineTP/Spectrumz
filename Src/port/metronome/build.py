"""Build the kit's firmware, or test the logic of its demo on the PC.

Usage:
    python build.py --ide <STM32CubeIDE folder>          the demo, which runs without an App
    python build.py --ide <STM32CubeIDE folder> --live   the product, directed by the App
    python build.py --test

Options for the firmware; each adds its name to metronome:
    --live        the App directs the stage over the Link, as in the CubeIDE project
    --measure     the 60, 120 and 180 BPM songs of the Flip measurement (criterion N4)
    --hold-dance  stay in the Dance, one song after the other, for measuring the inputs
    --stub-gyro   take the turn rate from io_stub_rate_mdps in RAM instead of the sensor
--ide defaults to the environment variable CUBEIDE_DIR.
The first form writes build/metronome.{elf,bin,map} with the GCC bundled in STM32CubeIDE, from the
same sources as the CubeIDE project in ../board: main.c, FreeRTOS, HAL, BSP, start-up code and
linker script.
It adds what the project does not have: the options above and warnings as errors on our own code.
The second form compiles test_demo.c with $CC (default gcc) and runs it.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
SRC = HERE.parents[1]  # Src/
OUT = HERE / "build"
DEMO = "STAGE_DEMO"  # every build but --live: the script of demo.c directs the stage
OPTIONS = {"measure": "DEMO_MEASURE", "hold_dance": "DEMO_HOLD_DANCE", "stub_gyro": "IO_STUB_GYRO_RATE"}
CPU = ["-mcpu=cortex-m4", "-mthumb", "-mfpu=fpv4-sp-d16", "-mfloat-abi=hard"]
WARN = ["-Wall", "-Wextra"]
BOARD = HERE.parent / "board"  # the CubeMX project
EDITED = {"main.c", "freertos.c", "stm32f4xx_it.c", "link_uart.c", "audio_out.c", "board_port.c",
          "screen.c", "screen_stats.c", "panel.c", "stage_live.c", "scene_draw.c", "io.c"}  # files in Core/Src with code of ours


def run(cmd: list) -> subprocess.CompletedProcess:
    """Runs one tool in this folder and keeps its output."""
    return subprocess.run([str(c) for c in cmd], capture_output=True, text=True, cwd=HERE)


def test() -> int:
    """Compiles the scene machine and the script for the PC, warnings as errors, and runs the test."""
    OUT.mkdir(exist_ok=True)
    failed = 0
    for songs, define in (("show", []), ("measure", ["-DDEMO_MEASURE"]),
                          ("hold", ["-DDEMO_MEASURE", "-DDEMO_HOLD_DANCE"])):
        # Relative paths: MinGW's linker cannot write to an absolute path with non-ASCII letters.
        r = run([os.environ.get("CC", "gcc"), "-std=c11", "-O1", *WARN, "-Werror", *define,
                 "-I../../core", "-I.", "test_demo.c", "demo.c", "../../core/scene_machine.c",
                 "../../core/beat.c", "../../core/input.c", "-o", "build/test_demo.exe"])
        if r.returncode:
            print(r.stderr)
            return 1
        r = run([OUT / "test_demo.exe"])
        print(f"{songs} songs: {r.stdout.strip()}")
        failed |= r.returncode
    return failed


def find_gcc(ide: Path) -> Path:
    """The bin folder of the newest arm-none-eabi-gcc bundled in STM32CubeIDE."""
    name = "com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.*/tools/bin"
    found = sorted([*ide.glob(f"plugins/{name}"), *ide.glob(f"STM32CubeIDE/plugins/{name}")])
    if not found:
        sys.exit("no gnu-tools-for-stm32 plugin under --ide")
    return found[-1]


def firmware(ide: Path, options: list, live: bool) -> int:
    """Compiles, links and converts the firmware; prints its size and where screen_stats lies."""
    hal, bsp = BOARD / "Drivers/STM32F4xx_HAL_Driver", BOARD / "Drivers/BSP"
    rtos = BOARD / "Middlewares/Third_Party/FreeRTOS/Source"
    bindir = find_gcc(ide)
    tool = lambda n: shutil.which(f"arm-none-eabi-{n}", path=str(bindir))

    core = sorted((BOARD / "Core/Src").glob("*.c"))
    ours = [f for f in core if f.name in EDITED]
    ours += [HERE / f for f in ("stage_demo.c", "demo.c")]
    ours += [SRC / "core" / f for f in ("beat.c", "show.c", "scene.c", "input.c", "link.c", "board.c",
                                       "scene_machine.c")]
    theirs = [f for f in core if f.name not in EDITED]
    theirs += [BOARD / "Core/Startup/startup_stm32f429zitx.s", *sorted((hal / "Src").glob("*.c")),
               *sorted(bsp.rglob("*.c")), *sorted(rtos.rglob("*.c"))]
    include = [HERE, SRC, SRC / "core", BOARD / "Core/Inc", hal / "Inc",
               BOARD / "Drivers/CMSIS/Device/ST/STM32F4xx/Include", BOARD / "Drivers/CMSIS/Include",
               bsp / "STM32F429I-Discovery", bsp / "Components/ili9341", BOARD / "Utilities/Fonts",
               rtos / "include", rtos / "CMSIS_RTOS_V2", rtos / "portable/GCC/ARM_CM4F"]
    flags = CPU + ["-std=gnu11", "-g3", "-O2", "-ffunction-sections", "-fdata-sections",
                   "-DUSE_HAL_DRIVER", "-DSTM32F429xx",
                   # REVD: the BSP then looks for both gyroscopes, L3GD20 and I3G4250D.
                   "-DUSE_STM32F429I_DISCOVERY_REVD"]
    own_flags = [f"-D{OPTIONS[o]}" for o in options] + ([] if live else [f"-D{DEMO}"])
    name = "_".join(["metronome", *(["live"] if live else []), *options])
    # ST's folders as system headers, so -Werror judges only our own code.
    flags += [f"-I{p}" for p in include[:4]] + [a for p in include[4:] for a in ("-isystem", str(p))]
    # ST's objects are kept between builds; the stamp drops them when the compiler, the flags or
    # their folder change, and a newer source or CubeMX header does too. Our own files are always
    # compiled.
    newest_header = max(h.stat().st_mtime for h in (BOARD / "Core/Inc").glob("*.h"))
    st_dir, own_dir = OUT / "obj/st", OUT / "obj" / name
    stamp, want = st_dir / "stamp.txt", "\n".join([str(bindir), *flags])
    if not stamp.exists() or stamp.read_text(encoding="utf-8") != want:
        shutil.rmtree(st_dir, ignore_errors=True)
    st_dir.mkdir(parents=True, exist_ok=True)
    own_dir.mkdir(parents=True, exist_ok=True)
    stamp.write_text(want, encoding="utf-8")

    def compile_one(src: Path) -> tuple:
        """Compiles one file, or takes ST's from the last build."""
        obj = (own_dir if src in ours else st_dir) / (src.stem + ".o")
        if src in theirs and obj.exists() and obj.stat().st_mtime > max(src.stat().st_mtime, newest_header):
            return src, obj, None
        opts = CPU + ["-x", "assembler-with-cpp"] if src.suffix == ".s" else \
            flags + own_flags + WARN + ["-Werror"] if src in ours else flags + ["-w"]
        return src, obj, run([tool("gcc"), *opts, "-c", src, "-o", obj])

    with ThreadPoolExecutor(max_workers=2) as pool:
        done = list(pool.map(compile_one, ours + theirs))
    bad = [(src, r) for src, _, r in done if r and r.returncode]
    for src, r in bad:
        print(f"FAIL {src.name}\n{r.stderr}")
    if bad:
        return 1

    # Link with ST's linker script and newlib-nano, then make the raw image for flashing.
    elf = OUT / f"{name}.elf"
    r = run([tool("gcc"), *CPU, *[obj for _, obj, _ in done], "-T", BOARD / "STM32F429ZITX_FLASH.ld",
             "--specs=nosys.specs", "--specs=nano.specs", "-static", "-Wl,--gc-sections",
             f"-Wl,-Map={OUT / (name + '.map')}", "-Wl,--start-group", "-lc", "-lm",
             "-Wl,--end-group", "-o", elf])
    if r.returncode:
        print(f"LINK FAIL\n{r.stderr}")
        return 1
    run([tool("objcopy"), "-O", "binary", elf, OUT / f"{name}.bin"])
    size = run([tool("size"), elf]).stdout.splitlines()[1].split()
    stats = re.search(r"(?m)^([0-9a-f]+) \w screen_stats$", run([tool("nm"), elf]).stdout).group(1)
    print(f"{len(done)} files -> build/{name}.bin: text {size[0]} B, data {size[1]} B, bss {size[2]} B")
    print(f"screen_stats at 0x{stats}")
    return 0


def main() -> int:
    """Reads the arguments and picks the PC test or the firmware."""
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--test", action="store_true", help="test the logic on the PC instead")
    ap.add_argument("--live", action="store_true", help="the App directs the stage")
    ap.add_argument("--measure", action="store_true", help="60, 120 and 180 BPM songs")
    ap.add_argument("--hold-dance", action="store_true", help="never leave the Dance")
    ap.add_argument("--stub-gyro", action="store_true", help="turn rate from RAM")
    ap.add_argument("--ide", default=os.environ.get("CUBEIDE_DIR"))
    a = ap.parse_args()
    if a.test:
        return test()
    if not a.ide:
        ap.error("give --ide, or set CUBEIDE_DIR")
    if a.live and (a.measure or a.hold_dance):
        ap.error("--measure and --hold-dance change the demo's script, which --live leaves out")
    return firmware(Path(a.ide).resolve(), [o for o in OPTIONS if getattr(a, o)], a.live)


if __name__ == "__main__":
    sys.exit(main())
