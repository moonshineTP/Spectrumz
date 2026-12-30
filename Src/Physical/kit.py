"""One command line for the physical kit: its wires, its serial Link, its sound.

    python kit.py wiring                          measure everything once, without a sound
    python kit.py wiring --expect speaker rtc     a missing speaker or RTC is a failure
    python kit.py tone                            wiring, then 440 Hz for a second
    python kit.py link                            talk to the live firmware as the App does
    python kit.py link --sim                      the same against core/board.c, without a kit
    python kit.py reset                           restart the firmware in Flash

Close the App and any debug session first: the ST-LINK and the COM port serve one program at a time.
wiring, tone and reset need STM32CubeIDE: set CUBEIDE_DIR, or pass --ide before the command. link --sim needs a 64-bit
gcc ($CC, default gcc). Every command exits 0 when nothing failed.
"""
import argparse
import os
import sys
from pathlib import Path

import link
import wiring


def tools(args) -> wiring.Kit:
    """The compiler and the programmer inside STM32CubeIDE."""
    if not args.ide:
        raise SystemExit("pass --ide <STM32CubeIDE folder> or set CUBEIDE_DIR")
    return wiring.Kit(Path(args.ide))


def do_wiring(args) -> int:
    """Measures the wires; plays nothing."""
    return wiring.run(tools(args), args.port, args.expect, tone=False)


def do_tone(args) -> int:
    """Measures the wires, then plays 440 Hz if the amplifier's input has its capacitor."""
    return wiring.run(tools(args), args.port, ["speaker"], tone=True)


def do_link(args) -> int:
    """Tests the protocol against the kit or the simulated Board."""
    port = link.SimulatedPort() if args.sim else link.SerialPort(args.port)
    return link.run(port, args.only, args.tone)


def do_reset(args) -> int:
    """Restarts the firmware in Flash."""
    tools(args).reset()
    return 0


def main() -> int:
    """Reads the command line and runs one command."""
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--ide", default=os.environ.get("CUBEIDE_DIR"), help="STM32CubeIDE folder")
    ap.add_argument("--port", default="COM7", help="the ST-LINK's serial port")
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
