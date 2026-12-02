#!/usr/bin/env python3
"""Build a separate RAM-only loader from the user's existing rkbin.
No device commands, no changes to source rkbin or DDR binary."""
import argparse
import configparser
import os
from pathlib import Path
import subprocess

p = argparse.ArgumentParser(description=__doc__)
p.add_argument("--rkbin", required=True, type=Path)
p.add_argument("--payload", required=True, type=Path)
p.add_argument("--out", required=True, type=Path)
args = p.parse_args()
rkbin = args.rkbin.resolve(strict=True)
payload = args.payload.resolve(strict=True)
out = args.out.resolve()
if out.name != "mipi-diag-RAM-ONLY.bin":
    p.error("output name must be mipi-diag-RAM-ONLY.bin")
if out.exists() or (out == rkbin or rkbin in out.parents):
    p.error("output must be new and outside rkbin")
if not payload.is_file() or not 0 < payload.stat().st_size <= 65536:
    p.error("invalid diagnostic payload size")
ini = rkbin / "RKBOOT/RK3588MINIALL.ini"
merger = rkbin / "tools/boot_merger"
cfg = configparser.ConfigParser(interpolation=None)
cfg.optionxform = str
with ini.open() as f:
    cfg.read_file(f)
ddr = "bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin"
if (cfg["CHIP_NAME"]["NAME"] != "RK3588" or
    cfg["CODE471_OPTION"]["Path1"] != ddr or
    cfg["LOADER_OPTION"]["FlashData"] != ddr or
    cfg["CODE471_OPTION"]["NUM"] != "1" or
    cfg["CODE472_OPTION"]["NUM"] != "1"):
    p.error("unexpected original loader layout; inspect manually")
if not (rkbin / ddr).is_file() or not merger.is_file():
    p.error("original DDR binary or boot_merger missing")
for path in (payload, out):
    if any(ch.isspace() for ch in str(path)):
        p.error("use paths without whitespace")
out.parent.mkdir(parents=True, exist_ok=True)
cfg["CODE472_OPTION"]["Path1"] = os.path.relpath(payload, rkbin)
cfg["LOADER_OPTION"]["FlashBoot"] = os.path.relpath(payload, rkbin)
cfg["OUTPUT"]["PATH"] = os.path.relpath(out, rkbin)
# Preserve vendor formatting; do not rewrite the original INI.
import tempfile
with tempfile.NamedTemporaryFile(mode="w", suffix=".ini", dir=out.parent, delete=False) as f:
    tmp = Path(f.name)
    cfg.write(f, space_around_delimiters=False)
try:
    subprocess.run([str(merger), os.path.relpath(tmp, rkbin)], cwd=rkbin, check=True)
finally:
    try:
        tmp.unlink()
    except FileNotFoundError:
        pass
if not out.is_file() or out.stat().st_size == 0:
    raise SystemExit("boot_merger did not produce a loader")
print(f"{out}: RAM ONLY, rkdeveloptool db only; NEVER flash or use ul")
