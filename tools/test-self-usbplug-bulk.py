#!/usr/bin/env python3
"""V4 专用 USB 回环测试；仅访问测试 PID，且先验证只读版本标识。"""
import argparse
import random
import sys
import time

import usb.core
import usb.util


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rounds", type=int, default=32)
    parser.add_argument("--timeout", type=int, default=3000)
    args = parser.parse_args()
    if not 1 <= args.rounds <= 10000 or not 100 <= args.timeout <= 30000:
        parser.error("rounds: 1..10000, timeout: 100..30000 ms")
    devices = list(usb.core.find(find_all=True, idVendor=0x1209, idProduct=0x0001))
    if len(devices) != 1:
        raise RuntimeError("须恰好有一个 1209:0001 测试设备")
    dev = devices[0]
    if dev.bcdDevice != 0x0400:
        raise RuntimeError("不是 V4 设备，拒绝 Bulk 写入")
    ping = bytes(dev.ctrl_transfer(0xc0, 0x51, 0, 0, 8, timeout=args.timeout))
    if ping != b"DDRUSBV4":
        raise RuntimeError("V4 版本检查失败，拒绝 Bulk 写入")
    cfg = dev.get_active_configuration()
    iface = cfg[(0, 0)]
    ep_out = usb.util.find_descriptor(iface, bEndpointAddress=0x01)
    ep_in = usb.util.find_descriptor(iface, bEndpointAddress=0x81)
    if ep_out is None or ep_in is None:
        raise RuntimeError("缺少 Bulk 端点")
    for ep in (ep_out, ep_in):
        if usb.util.endpoint_type(ep.bmAttributes) != usb.util.ENDPOINT_TYPE_BULK:
            raise RuntimeError("端点不是 Bulk")
        if ep.wMaxPacketSize not in (64, 512):
            raise RuntimeError("端点最大包长异常")
    print("V4 ping PASS, OUT/IN MPS:", ep_out.wMaxPacketSize, ep_in.wMaxPacketSize)
    # 不调用 set_configuration/reset，以免重置已经运行的诊断状态机。
    rng = random.Random(3588)
    usb.util.claim_interface(dev, 0)
    start = time.monotonic()
    try:
        for n in range(1, args.rounds + 1):
            payload = n.to_bytes(4, "little") + bytes(rng.randrange(256) for _ in range(508))
            if ep_out.write(payload, timeout=args.timeout) != 512:
                raise RuntimeError("Bulk OUT 长度错误")
            reply = bytes(ep_in.read(512, timeout=args.timeout))
            if reply != payload:
                raise RuntimeError(f"第 {n} 轮数据不一致，收到 {len(reply)} 字节")
            if n <= 4 or n % 32 == 0 or n == args.rounds:
                print(f"ROUND {n} PASS")
    finally:
        usb.util.release_interface(dev, 0)
        usb.util.dispose_resources(dev)
    elapsed = time.monotonic() - start
    print(f"BULK LOOPBACK PASS: {args.rounds} rounds, {args.rounds * 512} bytes each direction, {elapsed:.3f}s")


if __name__ == "__main__":
    try:
        main()
    except (RuntimeError, usb.core.USBError) as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        sys.exit(1)
