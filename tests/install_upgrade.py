#!/usr/bin/env python3
"""Verify installation, in-place upgrade, and the installed user Shell."""

import argparse
from pathlib import Path
import tempfile

from smoke import ROOT, VirtualMachine


def blank_disk(path):
    with path.open("wb") as image:
        image.truncate(16 * 1024 * 1024)


def boot(vm, session):
    vm.expect(session, timeout=10)
    vm.expect("xura> ", timeout=10)


def install(qemu, disk, iso, upgrade=False):
    with VirtualMachine(qemu, disk, iso) as vm:
        boot(vm, "Live ISO session")
        vm.send("install")
        confirmation = "REINSTALL" if upgrade else "YES"
        vm.expect(f"Type {confirmation} to continue: ", timeout=10)
        vm.send(confirmation)
        vm.expect("Reinstallation complete." if upgrade else "Installation complete.", timeout=30)
        vm.expect("xura> ", timeout=10)


def check_installed(qemu, disk, retained=False):
    with VirtualMachine(qemu, disk) as vm:
        boot(vm, "Installed disk session")
        vm.command("install", "Already running from a hard disk.")
        if retained:
            vm.command("note", "\nupgrade note\r\n")
            vm.command("cat /keep.txt", "\noriginal file\r\n")
        vm.command("run /builtin/c_hello.elf", "Hello from a GCC-compiled C program!")
        vm.send("run /builtin/c_hold.elf")
        vm.expect("Foreground program running.", timeout=5)
        vm.process.stdin.write(b"\x03")
        vm.process.stdin.flush()
        assert "^C" in vm.expect("xura> ", timeout=5)
        vm.command("run /builtin/c_pipe_producer.elf | run /builtin/c_pipe_consumer.elf",
                   "\npipeline PASS\r\n")
        vm.command("write /new.txt after install", "\nOK\r\n")
    with VirtualMachine(qemu, disk) as vm:
        boot(vm, "Installed disk session")
        vm.command("cat /new.txt", "\nafter install\r\n")
        if retained:
            vm.command("cat /keep.txt", "\noriginal file\r\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qemu", default="qemu-system-x86_64")
    parser.add_argument("--iso", type=Path, default=ROOT / "build/xuraos-0.12.0-x86_64.iso")
    parser.add_argument("--legacy-iso", type=Path, help="Older ISO with install, note and write")
    args = parser.parse_args()
    iso = args.iso.resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix="xuraos-install-") as temp:
        disk = Path(temp) / "fresh.img"
        blank_disk(disk)
        install(args.qemu, disk, iso)
        check_installed(args.qemu, disk)
        if args.legacy_iso:
            disk = Path(temp) / "legacy.img"
            blank_disk(disk)
            install(args.qemu, disk, args.legacy_iso.resolve(strict=True))
            with VirtualMachine(args.qemu, disk) as vm:
                boot(vm, "Installed disk session")
                vm.command("note upgrade note", "Note saved.")
                vm.command("write /keep.txt original file", "\nOK\r\n")
            before = disk.read_bytes()
            with VirtualMachine(args.qemu, disk, iso) as vm:
                boot(vm, "Live ISO session")
                vm.send("install")
                vm.expect("Type REINSTALL to continue: ", timeout=10)
                vm.command("NO", "Reinstallation cancelled.")
            assert disk.read_bytes() == before, "Cancelling changed the disk"
            install(args.qemu, disk, iso, upgrade=True)
            after = disk.read_bytes()
            assert after[65 * 512:128 * 512] == before[65 * 512:128 * 512]
            assert after[191 * 512:] == before[191 * 512:]
            check_installed(args.qemu, disk, retained=True)
    print("PASS: installed Shell, persistent files, and requested upgrade checks.")


if __name__ == "__main__":
    main()
