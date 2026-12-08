#!/usr/bin/env bash
# Build the stable polling backend of libusb for native Windows rkboot.
set -euo pipefail
version=1.0.30
prefix="${1:-$HOME/.local/rkboot-win64-${version}-poll}"
for tool in curl tar make x86_64-w64-mingw32-gcc; do
    command -v "$tool" >/dev/null || { echo "Missing tool: $tool" >&2; exit 1; }
done
mkdir -p "$prefix"
prefix="$(cd "$prefix" && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
curl -fL --retry 2 "https://github.com/libusb/libusb/releases/download/v${version}/libusb-${version}.tar.bz2" -o "$work/libusb.tar.bz2"
tar -xjf "$work/libusb.tar.bz2" -C "$work"
cd "$work/libusb-${version}"
./configure --host=x86_64-w64-mingw32 --prefix="$prefix" \
    --disable-windows-hotplug --disable-shared --enable-static
make -j"$(nproc)"
make install
test -f "$prefix/lib/libusb-1.0.a"
test -f "$prefix/include/libusb-1.0/libusb.h"
printf 'Windows libusb polling build installed: %s\n' "$prefix"
