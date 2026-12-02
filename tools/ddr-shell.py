#!/usr/bin/env python3
"""Ubuntu 端 RK3588 USB Shell：查询状态、执行已安装应用。"""
import argparse
import importlib.util
import pathlib
import struct
import sys
import shlex

spec = importlib.util.spec_from_file_location("hotload", pathlib.Path(__file__).with_name("hotload-ddr.py"))
hotload = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hotload)

NAMES = ("app", "mipi", "emmc")
HELP = "help | version | status | apps | usb | emmc | run app | run emmc | run mipi | clear | exit"

def snapshot(t):
    b = struct.unpack("<32I", t.command(0xd7, read=128))
    if b[0] != 0x31534852 or b[9] != 0x1101:
        raise RuntimeError("unexpected shell status ABI")
    return b

def execute(words):
    if not words:
        return
    cmd = " ".join(words)
    if cmd == "help":
        print(HELP)
        return
    if cmd in ("clear", "cls"):
        print("\033[2J\033[H", end="", flush=True)
        return
    if cmd not in ("version", "status", "apps", "usb", "emmc", "clear-uart",
                   "run app", "run emmc", "run mipi", "mipi"):
        raise ValueError("unknown command; type help")
    dev = hotload.find_loader()
    if dev.bcdDevice < 0x1100:
        raise RuntimeError("resident loader V11 or later required")
    hotload.usb.util.claim_interface(dev, 0)
    try:
        t = hotload.Transport(dev)
        if cmd.startswith("run ") or cmd == "mipi":
            name = words[1] if len(words) == 2 else "mipi"
            kind = NAMES.index(name)
            if dev.bcdDevice >= 0x1101:
                s = snapshot(t)
                if not s[10+4*kind]:
                    raise RuntimeError(f"{name}: not loaded; upload the app first")
                if kind == 1 and s[5]:
                    raise RuntimeError("mipi already attempted; display cold-state recovery required")
            t.command(0xd6, struct.pack("<I", kind))
            print(f"{name}: run acknowledged; execution result on UART", flush=True)
            print("Wait for app end before sending another USB command.")
            return
        if cmd == "version":
            print(f"resident loader bcdDevice={dev.bcdDevice:04x}")
            return
        if dev.bcdDevice < 0x1101:
            raise RuntimeError("query/clear-uart requires V11.1; run works on V11")
        if cmd == "clear-uart":
            t.command(0xd8)
            print("UART clear acknowledged")
            return
        s = snapshot(t)
        if cmd == "apps":
            for i, name in enumerate(NAMES):
                size, crc, runs, result = s[10+4*i:14+4*i]
                print(f"{name}: {size} bytes, crc32={crc:08x}, runs={runs}, "
                      f"last_result={result:#010x}" if size else f"{name}: empty")
            print(f"mipi attempted: {bool(s[5])}")
        elif cmd == "usb":
            print(f"configured={s[1]} dctl={s[6]:08x} dsts={s[7]:08x} event_count={s[8]}")
        else:
            print(f"usb configured={s[1]} emmc ready={s[2]} sectors={s[3]}")
            if s[3]:
                print(f"capacity={s[3]*512} bytes")
            if cmd == "status":
                print(f"upload state={s[4]} mipi attempted={bool(s[5])}")
    finally:
        try:
            hotload.usb.util.release_interface(dev, 0)
        except hotload.usb.core.USBError:
            pass
        hotload.usb.util.dispose_resources(dev)

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("command", nargs="*")
    args = p.parse_args()
    if args.command:
        execute(args.command)
        return
    print("RK3588 USB shell; type help")
    while True:
        try:
            words = shlex.split(input("cc@rk3588-usb:~$ "))
            if words in (["exit"], ["quit"]):
                return
            execute(words)
        except EOFError:
            return
        except (ValueError, OSError, RuntimeError, hotload.usb.core.USBError) as exc:
            print(f"ddr-shell: {exc}", file=sys.stderr)

if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, RuntimeError, hotload.usb.core.USBError) as exc:
        print(f"ddr-shell: {exc}", file=sys.stderr)
        sys.exit(1)
