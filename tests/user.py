#!/usr/bin/env python3
"""Run Ring 3 programs and verify isolation, page ownership, and cleanup."""

import argparse
from pathlib import Path
import re
import tempfile

from memory import read_stats
from smoke import ROOT, VirtualMachine
from tasks import task_table


def check_user(vm):
    vm.expect("User mode ready: Ring 3 and int 0x81")
    vm.expect("xura> ")
    initial = read_stats(vm)
    previous_id = 0
    for _ in range(3):
        vm.send("run")
        output = vm.expect("xura> ")
        assert "Hello from Ring 3!" in output
        pid = int(re.search(r"User PID (\d+) exited with status 0\.", output).group(1))
        assert pid > previous_id
        previous_id = pid
        vm.send("usertest")
        output = vm.expect("xura> ")
        for check in ("Ring 3 and private address spaces", "System calls and pointer checks",
                      "User page allocation and release", "Kernel memory protection",
                      "Read-only code and stack guard", "Non-executable user data",
                      "Privileged instructions and gates", "Process cleanup"):
            assert f"{check}: PASS" in output, output
        assert "User self-test passed." in output
        assert read_stats(vm) == initial, "User process leaked physical pages"
        tasks, _ = task_table(vm)
        assert set(tasks) == {0, 1}, "A terminated user process still owns a slot"
    vm.command("spawn", "Started demo task")
    vm.command("run", "Hello from Ring 3!")
    vm.command("echo kernel still running", "\r\nkernel still running\r\n")
    vm.command("break", "Breakpoint returned.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qemu", default="qemu-system-x86_64")
    parser.add_argument("--iso", type=Path, default=ROOT / "build/xuraos-0.10.0-x86_64.iso")
    parser.add_argument("--ram", type=int, nargs="+", default=[32, 128])
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="xuraos-user-test-") as temp:
        disk = Path(temp) / "disk.img"
        with disk.open("wb") as file:
            file.truncate(16 * 1024 * 1024)
        for ram in args.ram:
            with VirtualMachine(args.qemu, disk, args.iso.resolve(), memory=f"{ram}M") as vm:
                check_user(vm)
    print("\nPASS: Ring 3, user page allocation, isolation, syscalls and fault cleanup.")


if __name__ == "__main__":
    main()
