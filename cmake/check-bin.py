"""裸机镜像格式、大小检查；不负责编译。"""
import pathlib
import struct
import sys

src, dst, limit, kind = sys.argv[1:]
raw = pathlib.Path(src).read_bytes()
if not raw or len(raw) > int(limit):
    raise SystemExit(f"{src}: invalid size {len(raw)}, limit {limit}")
if kind == "raw":
    raw += bytes((-len(raw)) % 4)
else:
    if len(raw) < 20 or len(raw) % 4 or struct.unpack_from("<4I", raw) != (0x31504144, 1, 16, int(kind)):
        raise SystemExit(f"{src}: invalid DAP1 application header")
if len(raw) > int(limit):
    raise SystemExit("aligned image exceeds limit")
pathlib.Path(dst).write_bytes(raw)
print(f"{dst}: {len(raw)} bytes")
