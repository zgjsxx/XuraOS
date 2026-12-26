#!/usr/bin/env python3
"""Verify kernel task creation, PIT preemption, sleep, and resource cleanup."""

import argparse
from pathlib import Path
import re
import tempfile
import time

from memory import read_stats
from smoke import ROOT, VirtualMachine


def task_table(vm):
    vm.send("tasks")
    output = vm.expect("xura> ")
    tasks = {}
    for pid, state, ticks, switches, name in re.findall(
            r"^(\d+)\s+(\w+)\s+(\d+)\s+(\d+)\s+(\w+)\r?$", output, re.MULTILINE):
        tasks[int(pid)] = (state, int(ticks), int(switches), name)
    count = int(re.search(r"Context switches: (\d+)", output).group(1))
    return tasks, count


def check_selftest(vm):
    vm.send("tasktest")
    for check in ("Timer preemption", "Register restoration", "Sleep and idle",
                  "Private stacks and heap", "Task capacity and slot reuse",
                  "Task exit and stack reclamation"):
        vm.expect(f"{check}: PASS")
    vm.expect("Task self-test passed.")
    vm.expect("xura> ")


def check_tasks(qemu, disk, iso, ram):
    with VirtualMachine(qemu, disk, iso, memory=f"{ram}M") as vm:
        vm.expect("Scheduler ready: round robin, 5 ticks")
        vm.expect("xura> ")
        initial = read_stats(vm)
        for _ in range(3):
            check_selftest(vm)
            assert read_stats(vm) == initial, "Scheduler leaked physical pages"
        tasks, switches = task_table(vm)
        assert set(tasks) == {0, 1} and tasks[1][3] == "shell"
        assert tasks[0][1] > 0 and switches > 0, "Idle or context switching never ran"

        ids = []
        for _ in range(2):
            vm.send("spawn")
            output = vm.expect("xura> ")
            ids.append(int(re.search(r"Started demo task (\d+)\.", output).group(1)))
        assert len(set(ids)) == 2
        tasks, _ = task_table(vm)
        assert set(ids).issubset(tasks)
        during = read_stats(vm)
        assert during["Free pages"] < initial["Free pages"]
        vm.command("echo shell responsive", "\r\nshell responsive\r\n")
        vm.command("memtest", "Memory self-test passed.")
        time.sleep(0.35)
        tasks, later = task_table(vm)
        assert all(tasks[pid][1] > 0 and tasks[pid][2] > 0 for pid in ids)
        assert later > switches

        deadline = time.monotonic() + 12
        while time.monotonic() < deadline:
            tasks, _ = task_table(vm)
            if set(tasks) == {0, 1}:
                break
            time.sleep(0.25)
        else:
            raise AssertionError("Demo tasks did not exit")
        assert read_stats(vm) == initial, "Demo task stacks or tables leaked"
        vm.command("break", "Breakpoint returned.")
        check_selftest(vm)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qemu", default="qemu-system-x86_64")
    parser.add_argument("--iso", type=Path, default=ROOT / "build/xuraos-0.10.0-x86_64.iso")
    parser.add_argument("--ram", type=int, nargs="+", default=[32, 128])
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="xuraos-tasks-test-") as temp:
        disk = Path(temp) / "disk.img"
        with disk.open("wb") as file:
            file.truncate(16 * 1024 * 1024)
        for ram in args.ram:
            check_tasks(args.qemu, disk, args.iso.resolve(), ram)
    print("\nPASS: PIT preemption, kernel task lifecycles, and memory reclamation.")


if __name__ == "__main__":
    main()
