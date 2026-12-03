#!/usr/bin/env python3
"""无 BootROM 返回的 RAM-only 启动：只发送 471，再用自研 EP0 接收 472。"""
import argparse
import binascii
import pathlib
import struct
import time
import zlib

import usb.core
import usb.util


def find(vid, pid, timeout, predicate=lambda d: True):
    until = time.monotonic() + timeout
    while True:
        devices = [d for d in usb.core.find(find_all=True, idVendor=vid,
                                           idProduct=pid) if predicate(d)]
        if len(devices) > 1:
            raise RuntimeError("检测到多台目标设备，请只连接一台")
        if devices:
            return devices[0]
        if time.monotonic() >= until:
            raise RuntimeError("未找到 %04x:%04x；检查串口日志" % (vid, pid))
        time.sleep(0.2)


def raw_image(path, limit=65536):
    data = path.read_bytes()
    if not data or len(data) > limit or len(data) % 4:
        raise ValueError(f"需要 4 字节对齐且不超过 {limit//1024} KiB 的原始镜像")
    return data


def send_471(dev, data):
    # 与 rkdeveloptool RKU_DeviceRequest 一致：整段 CRC16，4096 字节控制传输。
    # 原始镜像已按 4 字节对齐，不会出现 4094/4095 边界特殊情况。
    packet = data + struct.pack(">H", binascii.crc_hqx(data, 0xffff))
    for off in range(0, len(packet), 4096):
        chunk = packet[off:off + 4096]
        last = off + len(chunk) == len(packet)
        try:
            n = dev.ctrl_transfer(0x40, 0x0c, 0, 0x471, chunk, timeout=5000)
            if n != len(chunk):
                raise RuntimeError("CODE471 短传输")
        except usb.core.USBError:
            if not last:
                raise
            print("最后一包状态阶段未确认，等待自研 USB 枚举验证")
    usb.util.dispose_resources(dev)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("code471", type=pathlib.Path)
    parser.add_argument("code472", type=pathlib.Path)
    args = parser.parse_args()
    first, second = raw_image(args.code471, 524288), raw_image(args.code472)
    if second[:4] != struct.pack("<I", 0xd5034fdf):
        raise ValueError("不是当前自研 CODE472 入口")
    second += bytes((-len(second)) % 512)
    if list(usb.core.find(find_all=True, idVendor=0x1209, idProduct=0x0447)):
        raise RuntimeError("已有接管设备，请断电进入 MaskROM 后重试")
    dev = find(0x2207, 0x350b, 3, lambda d: not (d.bcdUSB & 1))
    print("发送 CODE471:", len(first), "bytes", flush=True)
    send_471(dev, first)
    dev = find(0x1209, 0x0447, 30)
    # 等待主机完成枚举；只接受本实验的协议签名。
    if bytes(dev.ctrl_transfer(0xc0, 0x51, 0, 0, 8, timeout=5000)) != b"DDRUSBN1":
        raise RuntimeError("接管设备签名不符")
    print("自研 EP0 接管成功，开始上传 CODE472", flush=True)
    dev.ctrl_transfer(0x40, 0x52, len(second)//512, 0, b"", timeout=5000)
    for i in range(0, len(second), 512):
        n = dev.ctrl_transfer(0x40, 0x53, i//512, 0, second[i:i+512], timeout=5000)
        if n != 512:
            raise RuntimeError("CODE472 短传输")
    crc = zlib.crc32(second)
    dev.ctrl_transfer(0x40, 0x54, crc & 0xffff, crc >> 16, b"", timeout=5000)
    usb.util.dispose_resources(dev)
    print("CODE472 CRC 命令已确认，等待常驻 Loader", flush=True)
    dev = find(0x2207, 0x350b, 30, lambda d: d.bcdUSB & 1 and d.bcdDevice >= 0x1101)
    usb.util.dispose_resources(dev)
    print("自研 Loader 已枚举；请检查串口及 rkdeveloptool rl 读取回归")


if __name__ == "__main__":
    main()
