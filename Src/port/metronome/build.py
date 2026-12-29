"""Build the UC1 metronome demo, or test its logic on the PC.

Usage:
    python build.py --cube <STM32Cube_FW_F4 folder> --ide <STM32CubeIDE folder>
    python build.py --test

Options for the firmware; each adds its name to metronome:
    --measure     the 60, 120 and 180 BPM songs of the Flip measurement (criterion N4)
    --hold-dance  stay in the Dance, one song after the other, for measuring the inputs
    --stub-gyro   take the turn rate from io_stub_rate_mdps in RAM instead of the sensor
--cube and --ide default to the environment variables CUBE_F4_DIR and CUBEIDE_DIR.
The first form writes build/metronome.{elf,bin,map} with the GCC bundled in STM32CubeIDE. ST's
HAL, BSP, start-up code and linker script are used where the Cube package keeps them; nothing is
copied. The second form compiles test_demo.c with $CC (default gcc) and runs it.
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
OPTIONS = {"measure": "DEMO_MEASURE", "hold_dance": "DEMO_HOLD_DANCE", "stub_gyro": "IO_STUB_GYRO_RATE"}
CPU = ["-mcpu=cortex-m4", "-mthumb", "-mfpu=fpv4-sp-d16", "-mfloat-abi=hard"]
WARN = ["-Wall", "-Wextra"]
HAL_MODULES = ["hal", "hal_cortex", "hal_dma", "hal_dma2d", "hal_flash", "hal_flash_ex",
               "hal_gpio", "hal_i2c", "hal_i2c_ex", "hal_ltdc", "hal_pwr", "hal_pwr_ex",
               "hal_rcc", "hal_rcc_ex", "hal_sdram", "hal_spi", "hal_tim", "hal_tim_ex", "ll_fmc"]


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
                 "-I../../core", "-I.", "test_demo.c", "demo.c", "scene_machine.c",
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


def firmware(cube: Path, ide: Path, options: list) -> int:
    """Compiles, links and converts the firmware; prints its size and where demo_stats lies."""
    example = cube / "Projects/STM32F429I-Discovery/Examples/BSP"
    hal, bsp = cube / "Drivers/STM32F4xx_HAL_Driver", cube / "Drivers/BSP"
    if not example.is_dir():
        sys.exit("--cube is not an STM32Cube_FW_F4 folder")
    bindir = find_gcc(ide)
    tool = lambda n: shutil.which(f"arm-none-eabi-{n}", path=str(bindir))

    ours = [HERE / f for f in ("main.c", "demo.c", "scene_machine.c", "scene_draw.c", "io.c")]
    ours += [SRC / "core" / f for f in ("beat.c", "show.c", "scene.c", "input.c")]
    ide_dir = example / "STM32CubeIDE"
    theirs = [example / "Src/system_stm32f4xx.c",
              ide_dir / "Example/Startup/startup_stm32f429zitx.s",
              ide_dir / "Example/User/syscalls.c", ide_dir / "Example/User/sysmem.c",
              bsp / "STM32F429I-Discovery/stm32f429i_discovery.c",
              bsp / "STM32F429I-Discovery/stm32f429i_discovery_lcd.c",
              bsp / "STM32F429I-Discovery/stm32f429i_discovery_sdram.c",
              bsp / "STM32F429I-Discovery/stm32f429i_discovery_gyroscope.c",
              bsp / "Components/ili9341/ili9341.c", bsp / "Components/l3gd20/l3gd20.c",
              bsp / "Components/i3g4250d/i3g4250d.c"]
    theirs += [hal / f"Src/stm32f4xx_{m}.c" for m in HAL_MODULES]
    include = [HERE, SRC, SRC / "core", example / "Inc", hal / "Inc",
               cube / "Drivers/CMSIS/Device/ST/STM32F4xx/Include", cube / "Drivers/CMSIS/Include",
               bsp / "STM32F429I-Discovery", bsp / "Components/ili9341", cube / "Utilities/Fonts"]
    flags = CPU + ["-std=gnu11", "-g3", "-O2", "-ffunction-sections", "-fdata-sections",
                   "-DUSE_HAL_DRIVER", "-DSTM32F429xx", "-DHAL_TIM_MODULE_ENABLED",
                   # REVD: the BSP then looks for both gyroscopes, L3GD20 and I3G4250D.
                   "-DUSE_STM32F429I_DISCOVERY_REVD"]
    own_flags = [f"-D{OPTIONS[o]}" for o in options]
    name = "_".join(["metronome", *options])
    # ST's folders as system headers, so -Werror judges only our own code.
    flags += [f"-I{p}" for p in include[:3]] + [a for p in include[3:] for a in ("-isystem", str(p))]
    # ST's objects are kept between builds; the stamp drops them when the compiler, the flags or
    # the Cube package change. Our own files are always compiled.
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
        if src in theirs and obj.exists():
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
    r = run([tool("gcc"), *CPU, *[obj for _, obj, _ in done], "-T", ide_dir / "STM32F429ZITX_FLASH.ld",
             "--specs=nosys.specs", "--specs=nano.specs", "-static", "-Wl,--gc-sections",
             f"-Wl,-Map={OUT / (name + '.map')}", "-Wl,--start-group", "-lc", "-lm",
             "-Wl,--end-group", "-o", elf])
    if r.returncode:
        print(f"LINK FAIL\n{r.stderr}")
        return 1
    run([tool("objcopy"), "-O", "binary", elf, OUT / f"{name}.bin"])
    size = run([tool("size"), elf]).stdout.splitlines()[1].split()
    stats = re.search(r"(?m)^([0-9a-f]+) \w demo_stats$", run([tool("nm"), elf]).stdout).group(1)
    print(f"{len(done)} files -> build/{name}.bin: text {size[0]} B, data {size[1]} B, bss {size[2]} B")
    print(f"demo_stats at 0x{stats}")
    return 0


def main() -> int:
    """Reads the arguments and picks the PC test or the firmware."""
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--test", action="store_true", help="test the logic on the PC instead")
    ap.add_argument("--measure", action="store_true", help="60, 120 and 180 BPM songs")
    ap.add_argument("--hold-dance", action="store_true", help="never leave the Dance")
    ap.add_argument("--stub-gyro", action="store_true", help="turn rate from RAM")
    ap.add_argument("--cube", default=os.environ.get("CUBE_F4_DIR"))
    ap.add_argument("--ide", default=os.environ.get("CUBEIDE_DIR"))
    a = ap.parse_args()
    if a.test:
        return test()
    if not a.cube or not a.ide:
        ap.error("give --cube and --ide, or set CUBE_F4_DIR and CUBEIDE_DIR")
    return firmware(Path(a.cube).resolve(), Path(a.ide).resolve(), [o for o in OPTIONS if getattr(a, o)])


if __name__ == "__main__":
    sys.exit(main())
