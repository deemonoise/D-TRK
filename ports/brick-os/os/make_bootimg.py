#!/usr/bin/env python3
"""Repack Allwinner sun50iw10p1 ANDROID! v0 boot.img with a custom kernel and/or initramfs."""
import argparse
import hashlib
import os
import struct
import sys


def align_up(n: int, page_size: int) -> int:
    return ((n + page_size - 1) // page_size) * page_size


def extract_kernel(donor_boot_img: str) -> bytes:
    with open(donor_boot_img, "rb") as f:
        hdr = f.read(2048)
        magic, ksize, kaddr, rsize, raddr, ssize, saddr, taddr, pgsz = struct.unpack(
            "<8sIIIIIIII", hdr[:40]
        )
        if magic != b"ANDROID!":
            raise ValueError(f"Unsupported boot.img magic: {magic!r}")
        f.seek(pgsz)
        return f.read(ksize)


def pack_bootimg(kernel_bytes: bytes, ramdisk_bytes: bytes, out_path: str) -> None:
    pgsz = 2048
    kaddr = 0x40080000
    raddr = 0x42000000
    saddr = 0x40F00000
    taddr = 0x40000100
    name = b"sun50i_arm64"
    cmdline = (
        b"loglevel=0 initcall_debug=0 console=tty0 console=ttyS0,115200 "
        b"rootwait root=/dev/mmcblk0p4 init=/sbin/init"
    )

    sha = hashlib.sha1()
    sha.update(kernel_bytes)
    sha.update(struct.pack("<I", len(kernel_bytes)))
    sha.update(ramdisk_bytes)
    sha.update(struct.pack("<I", len(ramdisk_bytes)))
    sha.update(b"")
    sha.update(struct.pack("<I", 0))
    digest = sha.digest().ljust(32, b"\x00")

    hdr = struct.pack(
        "<8sIIIIIIIIII16s512s32s1024s",
        b"ANDROID!",
        len(kernel_bytes),
        kaddr,
        len(ramdisk_bytes),
        raddr,
        0,
        saddr,
        taddr,
        pgsz,
        0,
        0,
        name.ljust(16, b"\x00"),
        cmdline.ljust(512, b"\x00"),
        digest,
        b"\x00" * 1024,
    )
    hdr = hdr.ljust(pgsz, b"\x00")

    kpad = b"\x00" * (align_up(len(kernel_bytes), pgsz) - len(kernel_bytes))
    rpad = b"\x00" * (align_up(len(ramdisk_bytes), pgsz) - len(ramdisk_bytes))

    with open(out_path, "wb") as f:
        f.write(hdr)
        f.write(kernel_bytes)
        f.write(kpad)
        f.write(ramdisk_bytes)
        f.write(rpad)

    total = os.path.getsize(out_path)
    print(
        f"Packed {out_path}: kernel={len(kernel_bytes)} B, "
        f"ramdisk={len(ramdisk_bytes)} B, total={total} B"
    )


def main() -> int:
    p = argparse.ArgumentParser()
    p.add_argument("--donor", required=True, help="Donor boot.img (used to extract Image if --kernel omitted)")
    p.add_argument("--kernel", default="", help="Optional custom uncompressed ARM64 Image")
    p.add_argument("--ramdisk", required=True, help="Path to initramfs.cpio.gz")
    p.add_argument("--out", required=True, help="Output boot.img path")
    args = p.parse_args()

    if args.kernel:
        with open(args.kernel, "rb") as f:
            kernel_bytes = f.read()
    else:
        kernel_bytes = extract_kernel(args.donor)

    with open(args.ramdisk, "rb") as f:
        ramdisk_bytes = f.read()

    pack_bootimg(kernel_bytes, ramdisk_bytes, args.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
