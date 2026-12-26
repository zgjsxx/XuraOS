#!/usr/bin/env python3
"""Exercise XuraFS and executable loading on an isolated QEMU disk."""

import argparse
from pathlib import Path
import struct
import tempfile
import zlib

from smoke import ROOT, VirtualMachine


def directory(disk):
    with disk.open("rb") as file:
        file.seek(256 * 512)
        copies = [bytearray(file.read(512)) for _ in range(2)]
    for copy in copies:
        assert copy[:8] == b"XURAFS01"
        expected = struct.unpack_from("<I", copy, 12)[0]
        struct.pack_into("<I", copy, 12, 0)
        assert zlib.crc32(copy) == expected
    active = max(range(2), key=lambda i: struct.unpack_from("<I", copies[i], 8)[0])
    return active, copies[active]


def replace_hello(disk, image):
    """Change only the disk file, retaining a valid filesystem checksum."""
    active, metadata = directory(disk)
    assert metadata[32:41] == b"hello.elf"
    lba = 258 + 8 * metadata[59]
    struct.pack_into("<H", metadata, 56, len(image))
    struct.pack_into("<I", metadata, 60, zlib.crc32(image))
    struct.pack_into("<I", metadata, 12, zlib.crc32(metadata))
    with disk.open("r+b") as file:
        file.seek(lba * 512)
        file.write(image.ljust(4096, b"\0"))
        file.seek((256 + active) * 512)
        file.write(metadata)


def check_disk(qemu, disk, iso):
    with VirtualMachine(qemu, disk, iso) as vm:
        vm.expect("xura> ")
        vm.command("write a.txt test", "Live ISO is read-only.")
        vm.command("run pid.elf", "User PID 2 exited with status 0.")
        vm.send("install")
        vm.expect("Type YES to continue: ")
        vm.command("YES", "Installation complete.")
    with VirtualMachine(qemu, disk) as vm:
        vm.expect("XuraFS ready.")
        vm.expect("xura> ")
        vm.command("ls", "pid.elf")
        vm.command("mkdir /home", "OK")
        vm.command("mkdir home/sub", "OK")
        vm.command("write home/sub/a.txt first", "OK")
        vm.command("write /home/sub/a.txt second value", "OK")
        vm.command("ls home/sub", "a.txt  12 B")
        vm.command("rm home", "Directory not empty.")
        vm.command("mkdir home", "Path already exists.")
        vm.command("write missing/bad text", "Invalid path")
        vm.command("cat hello.elf", "Binary file.")
        vm.command("run home/sub/a.txt", "Invalid or unsupported ELF64")
        vm.command("run missing.elf", "File not found.")
        vm.command("run /pid.elf", "\r\n2\r\nUser PID 2 exited with status 0.")
    with VirtualMachine(qemu, disk) as vm:
        vm.expect("xura> ")
        vm.command("cat /home/sub/a.txt", "\r\nsecond value\r\n")
        vm.command("rm home/sub/a.txt", "OK")
        vm.command("rm home/sub", "OK")
        vm.command("rm home", "OK")
        for i in range(12):
            vm.command(f"write f{i} data", "OK")
        vm.command("mkdir more", "Directory table full.")
        vm.command("rm f0", "OK")
        vm.command("mkdir more", "OK")
        vm.command("write f1 newer", "OK")
    active, _ = directory(disk)
    with disk.open("r+b") as file:
        file.seek((256 + active) * 512 + 12)
        file.write(b"\0" * 4)
    with VirtualMachine(qemu, disk) as vm:
        vm.expect("xura> ")
        vm.command("cat f1", "\r\ndata\r\n")
        vm.command("write f1 recovered", "OK")
    original = (ROOT / "build/hello.elf").read_bytes()
    changed = original.replace(b"Hello from Ring 3!", b"Loaded from disk!!")
    assert changed != original and len(changed) == len(original)
    replace_hello(disk, changed)
    with VirtualMachine(qemu, disk) as vm:
        vm.expect("xura> ")
        vm.command("run", "Loaded from disk!!")
        vm.command("mem", "Allocated pages: 0")
    # A nonzero entry offset must skip the trap at the beginning of the RX page.
    # The program prints the initial bytes of its separate RW segment.
    data = b"Initialized data\n"
    code = (b"\x0f\x0b" + b"\x48\xbf" + struct.pack("<Q", 0x8000001000) +
            b"\xbe" + struct.pack("<I", len(data)) + b"\xb8\x01\0\0\0\xcd\x81" +
            b"\x31\xff\xb8\x05\0\0\0\xcd\x81")
    image = bytearray(original[:256])
    struct.pack_into("<Q", image, 24, 0x8000000002)
    struct.pack_into("<QQ", image, 96, len(code), len(code))
    struct.pack_into("<Q", image, 128, 512)
    struct.pack_into("<Q", image, 152, len(data))
    struct.pack_into("<Q", image, 168, 256)
    replace_hello(disk, (image + code).ljust(512, b"\0") + data)
    with VirtualMachine(qemu, disk) as vm:
        vm.expect("xura> ")
        vm.command("run", "Initialized data")
        vm.command("mem", "Allocated pages: 0")
    for offset, number in [(32, 2**64 - 1), (24, 0x10400), (96, 2**64 - 1)]:
        broken = bytearray(original)
        struct.pack_into("<Q", broken, offset, number)
        replace_hello(disk, broken)
        with VirtualMachine(qemu, disk) as vm:
            vm.expect("xura> ")
            vm.command("run", "Invalid or unsupported ELF64")
            vm.command("mem", "Allocated pages: 0")
    with disk.open("r+b") as file:
        file.seek(266 * 512)
        file.write(b"bad")
    with VirtualMachine(qemu, disk) as vm:
        vm.expect("xura> ")
        vm.command("run", "File read or checksum failed.")
        vm.command("run pid.elf", "exited with status 0.")
    # A nonempty, unrecognized filesystem area must never be initialized.
    with disk.open("r+b") as file:
        file.seek(256 * 512)
        file.write(b"\0" * 1024)
    before = disk.read_bytes()
    with VirtualMachine(qemu, disk) as vm:
        vm.expect("XuraFS unavailable.")
        vm.expect("xura> ")
        vm.command("write a.txt test", "XuraFS unavailable.")
    assert disk.read_bytes() == before


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qemu", default="qemu-system-x86_64")
    parser.add_argument("--iso", type=Path, default=ROOT / "build/xuraos-0.10.0-x86_64.iso")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="xuraos-fs-") as temp:
        disk = Path(temp) / "disk.img"
        with disk.open("wb") as file:
            file.truncate(16 * 1024 * 1024)
        check_disk(args.qemu, disk, args.iso.resolve())
    print("PASS: XuraFS persistence, recovery, disk ELF loading and invalid image rejection.")


if __name__ == "__main__":
    main()
