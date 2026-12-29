#!/usr/bin/env python3
"""Build the XuraOS kernel, bootable disk and El Torito ISO."""

import argparse
import os
from pathlib import Path
import struct
import subprocess

ROOT = Path(__file__).resolve().parent
BUILD = ROOT / "build"
KERNEL_SECTORS = 127
EXTENSION_LBA = 128
LONG_MODE_SIZE = 1024
SECTOR = 512
ISO_BLOCK = 2048
FLOPPY_SIZE = 1440 * 1024
VERSION = "0.12.0"


def toolchain(directory):
    if directory:
        directories = [Path(directory).resolve()]
    else:
        directories = [Path(path) for path in os.get_exec_path()]
        if os.name == "nt":
            clion = Path("D:/software/clion")
            directories.extend(clion.glob("CLion */bin/mingw/bin"))

    suffix = ".exe" if os.name == "nt" else ""
    for directory in directories:
        for prefix in ("x86_64-elf-", ""):
            tools = {
                name: directory / f"{prefix}{name}{suffix}"
                for name in ("gcc", "as", "ld", "objcopy")
            }
            if all(path.is_file() for path in tools.values()):
                return tools
    raise SystemExit(
        "GNU gcc/as/ld/objcopy not found. Supply --toolchain PATH or add them to PATH."
    )


def run(*command):
    print("+", subprocess.list2cmdline(map(str, command)), flush=True)
    subprocess.run([str(value) for value in command], cwd=BUILD, check=True)


def both16(value):
    return struct.pack("<H", value) + struct.pack(">H", value)


def both32(value):
    return struct.pack("<I", value) + struct.pack(">I", value)


def directory_record(extent, size, name, directory=False):
    record = bytearray(33 + len(name) + (len(name) % 2 == 0))
    record[0] = len(record)
    record[2:10] = both32(extent)
    record[10:18] = both32(size)
    record[18:25] = bytes((126, 1, 1, 0, 0, 0, 0))
    record[25] = 2 if directory else 0
    record[28:32] = both16(1)
    record[32] = len(name)
    record[33:33 + len(name)] = name
    return record


def make_iso(floppy):
    """Generate ISO 9660 with a BIOS El Torito 1.44 MB floppy boot catalog."""
    path_lba, path_big_lba = 19, 20
    root_lba, catalog_lba, image_lba = 21, 22, 23
    blocks = image_lba + len(floppy) // ISO_BLOCK
    image = bytearray(blocks * ISO_BLOCK)

    def block(index, data):
        image[index * ISO_BLOCK:index * ISO_BLOCK + len(data)] = data

    primary = bytearray(ISO_BLOCK)
    primary[:7] = b"\x01CD001\x01"
    primary[8:40] = b"XURAOS".ljust(32)
    primary[40:72] = f"XURAOS_{VERSION.replace('.', '_')}".encode().ljust(32)
    primary[80:88] = both32(blocks)
    primary[120:124] = both16(1)
    primary[124:128] = both16(1)
    primary[128:132] = both16(ISO_BLOCK)
    primary[132:140] = both32(10)
    struct.pack_into("<I", primary, 140, path_lba)
    struct.pack_into(">I", primary, 148, path_big_lba)
    root = directory_record(root_lba, ISO_BLOCK, b"\x00", True)
    primary[156:156 + len(root)] = root
    for start, length in ((190, 128), (318, 128), (446, 128), (574, 128),
                          (702, 37), (739, 37), (776, 37)):
        primary[start:start + length] = b" " * length
    for start in (813, 830, 847, 864):
        primary[start:start + 17] = b"2026010100000000\x00"
    primary[881] = 1
    block(16, primary)

    boot_record = bytearray(ISO_BLOCK)
    boot_record[:7] = b"\x00CD001\x01"
    boot_record[7:39] = b"EL TORITO SPECIFICATION".ljust(32, b"\x00")
    struct.pack_into("<I", boot_record, 71, catalog_lba)
    block(17, boot_record)
    block(18, b"\xffCD001\x01")

    block(path_lba, struct.pack("<BBIHBB", 1, 0, root_lba, 1, 0, 0))
    block(path_big_lba, struct.pack(">BBIHBB", 1, 0, root_lba, 1, 0, 0))
    root_contents = b"".join((
        root,
        directory_record(root_lba, ISO_BLOCK, b"\x01", True),
        directory_record(catalog_lba, ISO_BLOCK, b"BOOT.CAT;1"),
        directory_record(image_lba, len(floppy), b"XURAOS.IMG;1"),
    ))
    block(root_lba, root_contents)

    catalog = bytearray(ISO_BLOCK)
    catalog[0] = 1
    catalog[4:28] = b"XuraOS".ljust(24, b"\x00")
    catalog[30:32] = b"\x55\xaa"
    checksum = -sum(struct.unpack("<16H", catalog[:32])) & 0xffff
    struct.pack_into("<H", catalog, 28, checksum)
    catalog[32:34] = b"\x88\x02"
    struct.pack_into("<H", catalog, 38, 1)
    struct.pack_into("<I", catalog, 40, image_lba)
    block(catalog_lba, catalog)
    block(image_lba, floppy)
    return image


def build_apps(tools):
    """Wrap position-independent application code in a static ELF64 executable."""
    for name in ("hello", "pid", "parent"):
        run(tools["gcc"], "-m64", "-c", ROOT / f"apps/{name}.S", "-o", f"{name}.o")
        run(tools["objcopy"], "-O", "binary", "-j", ".text", f"{name}.o", f"{name}.bin")
        code = (BUILD / f"{name}.bin").read_bytes()
        base = 0x8000000000
        offset = 256
        ident = b"\x7fELF\x02\x01\x01".ljust(16, b"\0")
        header = struct.pack("<16sHHIQQQIHHHHHH", ident, 2, 62, 1, base, 64, 0,
                             0, 64, 56, 2, 0, 0, 0)
        # RX code and a separate zero-filled RW data page.
        header += struct.pack("<IIQQQQQQ", 1, 5, offset, base, base, len(code), len(code), 256)
        header += struct.pack("<IIQQQQQQ", 1, 6, 0, base + 4096, base + 4096, 0, 4096, 4096)
        image = header.ljust(offset, b"\0") + code
        if len(image) > 4096:
            raise SystemExit(f"{name}.elf exceeds one filesystem slot.")
        (BUILD / f"{name}.elf").write_bytes(image)
    user_c_options = [
        "-m64", "-march=x86-64", "-mabi=sysv", "-mno-red-zone",
        "-ffreestanding", "-fno-pie", "-fno-pic", "-fno-stack-protector",
        "-fno-asynchronous-unwind-tables", "-fno-unwind-tables", "-fno-builtin",
        "-mgeneral-regs-only", "-nostdinc", "-Os", "-Wall", "-Wextra", "-Werror",
    ]
    run(tools["gcc"], "-m64", "-c", ROOT / "apps/crt0.S", "-o", "crt0.o")
    for source in ("userlib", "c_hello", "c_file", "c_large", "user_shell", "c_fork", "c_args", "c_exec_args", "c_pipe_producer", "c_pipe_consumer", "c_hold"):
        run(tools["gcc"], *user_c_options, "-c", ROOT / f"apps/{source}.c",
            "-o", f"{source}.o")
    for name in ("c_hello", "c_file", "c_large", "user_shell", "c_fork", "c_args", "c_exec_args", "c_pipe_producer", "c_pipe_consumer", "c_hold"):
        run(tools["ld"], "-m", "i386pep", "--image-base", "0", "--disable-reloc-section",
            "--section-alignment", "16", "--file-alignment", "16", "-T", ROOT / "apps/user.ld",
            "-o", f"{name}.linked", "crt0.o", "userlib.o", f"{name}.o")
        run(tools["objcopy"], "-O", "binary", f"{name}.linked", f"{name}.bin")
        c_code = (BUILD / f"{name}.bin").read_bytes()
        if len(c_code) > 8192:
            raise SystemExit(f"{name}.elf exceeds one filesystem slot.")
        base = 0x8000000000
        offset = 256
        ident = b"\x7fELF\x02\x01\x01".ljust(16, b"\0")
        entry = base
        header = struct.pack("<16sHHIQQQIHHHHHH", ident, 2, 62, 1, entry, 64, 0,
                             0, 64, 56, 2, 0, 0, 0)
        code_pages = (len(c_code) + 4095) // 4096
        code_memsz = code_pages * 4096
        data_base = base + code_memsz
        header += struct.pack("<IIQQQQQQ", 1, 5, offset, base, base, len(c_code), code_memsz, 256)
        header += struct.pack("<IIQQQQQQ", 1, 6, 0, data_base, data_base, 0, 4096, 4096)
        (BUILD / f"{name}.elf").write_bytes(header.ljust(offset, b"\0") + c_code)
    run(tools["as"], "--64", ROOT / "apps/images.s", "-o", "images.o")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--toolchain", help="Directory containing GNU compiler and binutils")
    args = parser.parse_args()
    tools = toolchain(args.toolchain)
    os.environ["PATH"] = str(tools["gcc"].parent) + os.pathsep + os.environ["PATH"]
    BUILD.mkdir(exist_ok=True)
    target = subprocess.check_output([str(tools["gcc"]), "-dumpmachine"], text=True).strip()
    is_windows_target = "mingw" in target

    run(tools["as"], "--32", ROOT / "boot/boot.s", "-o", "boot.o")
    run(tools["objcopy"], "-O", "binary", "-j", ".text", "boot.o", "boot.bin")
    run(tools["as"], "--64", ROOT / "boot/long_mode.s", "-o", "long_mode.o")
    run(tools["objcopy"], "-O", "binary", "-j", ".text", "long_mode.o", "long_mode.bin")
    run(tools["as"], "--64", ROOT / "kernel/entry.s", "-o", "entry.o")
    run(tools["as"], "--64", ROOT / "kernel/interrupt_stubs.s", "-o", "interrupt_stubs.o")
    run(tools["gcc"], "-m64", "-c", ROOT / "kernel/user_program.S", "-o", "user_program.o")
    build_apps(tools)
    compiler_options = [
        "-m64", "-march=x86-64", "-mabi=sysv", "-mno-red-zone",
        "-ffreestanding", "-fno-pie", "-fno-pic", "-fno-stack-protector",
        "-fno-leading-underscore", "-fno-asynchronous-unwind-tables", "-fno-unwind-tables",
        "-fno-builtin", "-mgeneral-regs-only", "-Os", "-Wall", "-Wextra", "-Werror",
    ]
    modules = ("kernel", "shell", "disk", "fs", "elf", "interrupts", "memory", "heap",
               "memory_test", "tasks", "task_test", "user")
    for module in modules:
        run(tools["gcc"], *compiler_options, "-c", ROOT / f"kernel/{module}.c",
            "-o", f"{module}.o")
    linker_options = ["-m", "i386pep", "--image-base", "0", "--disable-reloc-section",
                      "--section-alignment", "16", "--file-alignment", "16"] if is_windows_target else [
                          "-m", "elf_x86_64", "--build-id=none"]
    run(tools["ld"], *linker_options, "-T", ROOT / "kernel/link.ld",
        "-o", "kernel.linked", "entry.o", *(f"{module}.o" for module in modules),
        "interrupt_stubs.o", "user_program.o", "images.o")
    run(tools["objcopy"], "-O", "binary", "kernel.linked", "kernel.bin")

    boot = (BUILD / "boot.bin").read_bytes()
    long_mode = (BUILD / "long_mode.bin").read_bytes()
    kernel = (BUILD / "kernel.bin").read_bytes()
    if len(boot) != SECTOR or boot[510:] != b"\x55\xaa":
        raise SystemExit("Invalid boot sector.")
    if not long_mode or len(long_mode) > LONG_MODE_SIZE:
        raise SystemExit("Long-mode boot stage exceeds its 1 KiB limit.")
    payload = long_mode.ljust(LONG_MODE_SIZE, b"\x00") + kernel
    if not kernel or len(payload) > KERNEL_SECTORS * SECTOR:
        raise SystemExit("Boot stage and kernel exceed the bootloader's 127-sector limit.")
    payload = payload.ljust(KERNEL_SECTORS * SECTOR, b"\x00")
    first = boot + payload[:64 * SECTOR]
    floppy = (first.ljust(EXTENSION_LBA * SECTOR, b"\0") + payload[64 * SECTOR:]).ljust(FLOPPY_SIZE, b"\0")
    (BUILD / "xuraos-floppy.img").write_bytes(floppy)
    iso = BUILD / f"xuraos-{VERSION}-x86_64.iso"
    iso.write_bytes(make_iso(floppy))
    print(f"Kernel: {len(kernel)} bytes")
    print(f"Bootable ISO: {iso} ({iso.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
