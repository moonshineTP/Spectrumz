"""One command line for the physical kit: its wires, its serial Link, its sound.

    python kit.py wiring                          measure everything once, without a sound
    python kit.py wiring --expect speaker rtc     a missing speaker or RTC is a failure
    python kit.py tone                            wiring, then 440 Hz for a second
    python kit.py link                            talk to the live firmware as the App does
    python kit.py link --sim                      the same against core/board.c, without a kit
    python kit.py reset                           restart the firmware in Flash

Close the App and any debug session first: the ST-LINK and the COM port serve one program at a time.
The kit's COM port is found by itself; --port before the command overrides it. wiring, tone and reset
need STM32CubeIDE: it is looked for in C:/ST, then set CUBEIDE_DIR or pass --ide before the command.
link --sim needs a 64-bit gcc ($CC, default gcc). Every command exits 0 when nothing failed.
"""
import argparse
import os
import sys
import winreg
from pathlib import Path

import link
import wiring

USB = r"SYSTEM\CurrentControlSet\Enum\USB"
PRESENT = r"HARDWARE\DEVICEMAP\SERIALCOMM"
ST_LINK = "VID_0483&PID_374B"  # ST-LINK/V2-B, the one on the DISC1


def present_ports() -> set:
    """The COM ports that exist right now."""
    try:
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, PRESENT) as k:
            return {winreg.EnumValue(k, i)[1] for i in range(winreg.QueryInfoKey(k)[1])}
    except OSError:  # no serial port at all
        return set()


def st_link_ports() -> set:
    """Every COM port Windows ever gave to an ST-LINK/V2-B, plugged in or not."""
    ports = set()
    with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, USB) as usb:
        for i in range(winreg.QueryInfoKey(usb)[0]):
            device = winreg.EnumKey(usb, i)
            if not device.upper().startswith(ST_LINK):
                continue
            with winreg.OpenKey(usb, device) as d:
                for j in range(winreg.QueryInfoKey(d)[0]):
                    try:
                        with winreg.OpenKey(d, winreg.EnumKey(d, j) + r"\Device Parameters") as p:
                            ports.add(winreg.QueryValueEx(p, "PortName")[0])
                    except OSError:  # the debug and disk parts have no port
                        pass
    return ports


def the_port(args) -> str:
    """--port, or the one ST-LINK that is plugged in."""
    if args.port:
        return args.port
    found = sorted(st_link_ports() & present_ports())
    if not found:
        raise SystemExit("no kit: plug the USB cable into the ST-LINK socket (CN1), or try another cable")
    if len(found) > 1:
        raise SystemExit(f"more than one ST-LINK: pass --port with one of {', '.join(found)}")
    return found[0]


def tools(args) -> wiring.Kit:
    """The compiler and the programmer inside STM32CubeIDE."""
    ide = args.ide or max(map(str, Path("C:/ST").glob("STM32CubeIDE_*")), default=None)
    if not ide:
        raise SystemExit("no STM32CubeIDE in C:/ST: pass --ide <its folder> or set CUBEIDE_DIR")
    return wiring.Kit(Path(ide))


def do_wiring(args) -> int:
    """Measures the wires; plays nothing."""
    return wiring.run(tools(args), the_port(args), args.expect, tone=False)


def do_tone(args) -> int:
    """Measures the wires, then plays 440 Hz if the amplifier's input has its capacitor."""
    return wiring.run(tools(args), the_port(args), ["speaker"], tone=True)


def do_link(args) -> int:
    """Tests the protocol against the kit or the simulated Board."""
    port = link.SimulatedPort() if args.sim else link.SerialPort(the_port(args))
    return link.run(port, args.only, args.tone)


def do_reset(args) -> int:
    """Restarts the firmware in Flash."""
    tools(args).reset()
    return 0


def main() -> int:
    """Reads the command line and runs one command."""
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--ide", default=os.environ.get("CUBEIDE_DIR"), help="STM32CubeIDE folder")
    ap.add_argument("--port", help="the ST-LINK's serial port, such as COM7; found by itself")
    commands = ap.add_subparsers(dest="command", required=True)

    sub = commands.add_parser("wiring", help="measure supply, serial port, modules and speaker chain")
    sub.add_argument("--expect", nargs="+", choices=wiring.MODULES, default=[], help="modules that must be there")
    sub.set_defaults(run=do_wiring)
    commands.add_parser("tone", help="wiring, then 440 Hz for a second").set_defaults(run=do_tone)
    sub = commands.add_parser("link", help="test the serial Link with the live firmware")
    sub.add_argument("--sim", action="store_true", help="core/board.c on the PC instead of the kit")
    sub.add_argument("--only", nargs="+", choices=link.TESTS, default=list(link.TESTS))
    sub.add_argument("--tone", action="store_true", help="a 440 Hz song; only after `tone` has passed")
    sub.set_defaults(run=do_link)
    commands.add_parser("reset", help="restart the firmware in Flash").set_defaults(run=do_reset)

    args = ap.parse_args()
    failed = args.run(args)
    print("nothing failed" if not failed else f"{failed} failed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
