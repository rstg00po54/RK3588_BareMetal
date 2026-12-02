#!/usr/bin/env python3
"""从原始纯 C 参数生成器导出固定频率表，并逐字回归对比。"""
import argparse
import ctypes as C
import pathlib
import random
import subprocess
import tempfile

U32 = C.c_uint32
R, P, T = U32 * 214, U32 * 37, U32 * 171


def load(cc, source, directory, compact):
    so = directory / ("compact.so" if compact else "original.so")
    cmd = [cc, "-std=c11", "-Os", "-Wall", "-Wextra", "-Werror",
           "-fPIC", "-shared", "-DDDR_COLD_ONLY"]
    if compact:
        cmd += ["-DDDR_TABLE_PARAMS", "-I", str(directory)]
    subprocess.check_call(cmd + [str(source), "-o", str(so)])
    lib = C.CDLL(str(so))
    fn = lib.params_lp4
    fn.argtypes = [C.POINTER(U32)] * 3 + [C.c_uint] * 3
    fn.restype = C.c_int
    return lib, fn


def generate(fn, freq, rank):
    r, p, t = R(), P(), T()
    r[0] = rank
    if fn(r, p, t, freq, 8, 1):
        raise RuntimeError("原始参数生成失败")
    return list(p), list(t)


def array(values, indent="    "):
    return "\n".join(indent + ", ".join("0x%08xu" % x for x in values[i:i+6]) + ","
                     for i in range(0, len(values), 6))


def make_header(fn):
    out = ["/* 自动生成：tools/gen-ddr-fixed-params.py；禁止手工修改。 */"]
    profiles, singles, timings = [], [], []
    for freq in (528, 1848):
        p, t = generate(fn, freq, 2)
        single_p, single_t = generate(fn, freq, 1)
        if t != single_t or any(a != b for i, (a, b) in enumerate(zip(p, single_p))
                                if i != 0x58 // 4):
            raise RuntimeError("单 Rank 参数差异不再局限于 P+0x58")
        profiles.append(p)
        singles.append(single_p[0x58 // 4])
        sparse = []
        for i, v in enumerate(t):
            if v:
                if i >= 256 or v > 0xffffff:
                    raise RuntimeError("参数超过稀疏表编码范围")
                sparse.append((i << 24) | v)
        timings.append(sparse)
        out += ["static const uint32_t cold_t_%d[] = {" % freq,
                array(sparse), "};"]
    out += ["static const uint32_t cold_p[2][37] = {",
            *[s for p in profiles for s in ("    {", array(p, "        "), "    },")],
            "};", "static const uint32_t cold_single_p58[2] = {",
            array(singles), "};", ""]
    return "\n".join(out), (74 + 2 + sum(map(len, timings))) * 4


def verify(original, compact):
    rng = random.Random(1848)
    r, p, t = R(), P(), T()
    n = 0
    for freq in (528, 1848, 24, 800):
        for typ in (7, 8, 9):
            for preserve in (0, 1, 2):
                for rank in (0, 1, 2, 3, 0xffffffff):
                    for _ in range(4):
                        rr = [rng.getrandbits(32) for _ in r]
                        rr[0] = rank
                        pp = [rng.getrandbits(32) for _ in p]
                        tt = [rng.getrandbits(32) for _ in t]
                        outputs = []
                        for fn in (original, compact):
                            # 使用相同地址，连 R 中的 P/T 指针也逐字比较。
                            r[:], p[:], t[:] = rr, pp, tt
                            rc = fn(r, p, t, freq, typ, preserve)
                            outputs.append((rc, list(r), list(p), list(t)))
                        if outputs[0] != outputs[1]:
                            raise RuntimeError("R/P/T mismatch: %r" %
                                               ((freq, typ, preserve, rank),))
                        n += 1
    return n


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", required=True)
    parser.add_argument("--source", type=pathlib.Path, required=True)
    parser.add_argument("--output", type=pathlib.Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="ddr-fixed-") as tmp:
        directory = pathlib.Path(tmp)
        original_lib, original = load(args.cc, args.source.resolve(), directory, False)
        header, size = make_header(original)
        (directory / "ddr_fixed_params.inc").write_text(header, encoding="utf-8")
        compact_lib, compact = load(args.cc, args.source.resolve(), directory, True)
        cases = verify(original, compact)
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(header, encoding="utf-8")
        print("DDR fixed params: %d bytes, %d R/P/T regression cases PASS" % (size, cases))


if __name__ == "__main__":
    main()
