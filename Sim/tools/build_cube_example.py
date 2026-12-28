"""Build an STM32CubeF4 example's STM32CubeIDE project with the GCC bundled in CubeIDE.

Usage:
    python -I build_cube_example.py <example dir> <out dir> [-D NAME ...] [-x FILE ...]

Sources come from <example dir>/STM32CubeIDE/.project (linked resources) plus the
startup, syscalls and sysmem files under STM32CubeIDE/Example. Include paths come
from .cproject. No CubeMX and no Eclipse run.
"""
import argparse
import glob
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

GCC_GLOB = ("C:/ST/STM32CubeIDE_2.2.0/STM32CubeIDE/plugins/"
            "com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.*/tools/bin/")
CPU = ["-mcpu=cortex-m4", "-mthumb", "-mfpu=fpv4-sp-d16", "-mfloat-abi=hard"]
ENV = {**os.environ, "TEMP": "C:/Users/admin/.tmp", "TMP": "C:/Users/admin/.tmp"}


def sources(ide: Path, exclude: set) -> list:
    text = (ide / ".project").read_text(encoding="utf-8")
    found = [ide.parents[int(n) - 1] / rel
             for n, rel in re.findall(r"PARENT-(\d+)-PROJECT_LOC/([^<]+)", text)]
    found += sorted((ide / "Example").rglob("*"))
    return [p for p in found if p.suffix in (".c", ".s") and p.name not in exclude]


def includes(ide: Path) -> list:
    text = (ide / ".cproject").read_text(encoding="utf-8")
    rels = sorted(set(re.findall(r'value="(\.\./[^"]+)"', text)))
    return [f"-I{(ide / 'Debug' / r).resolve()}" for r in rels]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("example", type=Path)
    ap.add_argument("out", type=Path)
    ap.add_argument("-D", dest="defines", action="append", default=[])
    ap.add_argument("-x", dest="exclude", action="append", default=[])
    a = ap.parse_args()

    ide = a.example.resolve() / "STM32CubeIDE"
    bindir = Path(glob.glob(GCC_GLOB)[0])
    gcc = str(bindir / "arm-none-eabi-gcc.exe")
    objdir = a.out / "obj"
    objdir.mkdir(parents=True, exist_ok=True)

    srcs = sources(ide, set(a.exclude))
    assert len({s.stem for s in srcs}) == len(srcs), "duplicate source stems"
    cflags = CPU + ["-std=gnu11", "-g3", "-O0", "-pipe", "-ffunction-sections",
                    "-fdata-sections", "-Wall"] + [f"-D{d}" for d in a.defines] + includes(ide)

    def compile_one(src: Path):
        obj = objdir / (src.stem + ".o")
        flags = CPU + ["-x", "assembler-with-cpp"] if src.suffix == ".s" else cflags
        r = subprocess.run([gcc, *flags, "-c", str(src), "-o", str(obj)],
                           capture_output=True, text=True, env=ENV)
        return src, obj, r

    with ThreadPoolExecutor(max_workers=2) as pool:
        results = list(pool.map(compile_one, srcs))
    failed = [(s, r) for s, _, r in results if r.returncode]
    for s, r in failed:
        print(f"FAIL {s.name}\n{r.stderr}")
    if failed:
        return 1

    elf = a.out / f"{a.example.name}.elf"
    link = [gcc, *CPU, *[str(o) for _, o, _ in results], "-T", str(ide / next(ide.glob("*_FLASH.ld")).name),
            "--specs=nosys.specs", "--specs=nano.specs", "-static", "-Wl,--gc-sections",
            f"-Wl,-Map={a.out / (a.example.name + '.map')}",
            "-Wl,--start-group", "-lc", "-lm", "-Wl,--end-group", "-o", str(elf)]
    r = subprocess.run(link, capture_output=True, text=True, env=ENV)
    if r.returncode:
        print(f"LINK FAIL\n{r.stderr}")
        return 1
    print(f"{len(srcs)} sources -> {elf}")
    print(subprocess.run([str(bindir / "arm-none-eabi-size.exe"), str(elf)],
                         capture_output=True, text=True).stdout)
    return 0


if __name__ == "__main__":
    sys.exit(main())
