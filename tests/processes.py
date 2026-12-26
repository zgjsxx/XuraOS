#!/usr/bin/env python3
"""Verify process spawning, blocking wait, exit records, and orphan cleanup."""

import argparse
from pathlib import Path
import tempfile

from memory import read_stats
from smoke import ROOT, VirtualMachine


def check(vm):
    vm.expect("xura> ")
    initial = read_stats(vm)
    vm.command("run parent.elf", "Both children exited successfully.")
    vm.command("run c_hello.elf", "Hello from a GCC-compiled C program!")
    assert read_stats(vm) == initial
    vm.send("proctest")
    output = vm.expect("xura> ")
    for line in ("Spawn, wait and pointer checks", "Orphan cleanup",
                 "Process capacity and fault status", "Process resource reclamation"):
        assert f"{line}: PASS" in output, output
    assert "Process self-test passed." in output
    assert read_stats(vm) == initial
    vm.command("tasks", "Context switches:")
    vm.command("run missing.elf", "File not found.")
    vm.command("run parent.elf", "Both children exited successfully.")
    assert read_stats(vm) == initial


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qemu", default="qemu-system-x86_64")
    parser.add_argument("--iso", type=Path, default=ROOT / "build/xuraos-0.10.0-x86_64.iso")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="xuraos-process-") as temp:
        disk = Path(temp) / "disk.img"
        with disk.open("wb") as file:
            file.truncate(16 * 1024 * 1024)
        with VirtualMachine(args.qemu, disk, args.iso.resolve()) as vm:
            check(vm)
    print("PASS: process creation, blocking wait, exit records and orphan cleanup.")


if __name__ == "__main__":
    main()
