#!/usr/bin/env python3
"""Exercise blocking pipe I/O, EOF, and child reaping through the Shell."""

import argparse
from pathlib import Path
import socket
import tempfile
import time

from interrupts import monitor_command
from smoke import ROOT, VirtualMachine


def check_interrupt(vm, monitor, command, keyboard=False):
    vm.send(command)
    vm.expect("Foreground program running.\r\n", timeout=5)
    # Give the other stage time to reach its empty-read or full-write wait.
    time.sleep(0.15)
    if keyboard:
        monitor_command(monitor, "sendkey ctrl-c 25")
    else:
        vm.process.stdin.write(b"\x03")
        vm.process.stdin.flush()
    output = vm.expect("xura> ", timeout=5)
    assert "^C" in output.splitlines() and "failed" not in output, output


def check(vm, monitor):
    vm.expect("xura> ", timeout=10)
    producer = "run /c_pipe_producer.elf"
    consumer = "run /c_pipe_consumer.elf"
    hold = "run /c_hold.elf"
    check_interrupt(vm, monitor, hold, keyboard=True)
    for _ in range(5):
        check_interrupt(vm, monitor, f"{hold} | {consumer}")
        check_interrupt(vm, monitor, f"{producer} | {hold}")

    vm.process.stdin.write(b"echo cancelled")
    vm.process.stdin.flush()
    vm.expect("echo cancelled", timeout=5)
    vm.process.stdin.write(b"\x03")
    vm.process.stdin.flush()
    output = vm.expect("xura> ", timeout=5)
    assert "^C\r\n" in output and "\ncancelled\r\n" not in output, output
    for command in (f"run /missing.elf | {consumer}", f"{producer} | run /missing.elf"):
        vm.send(command)
        output = vm.expect("xura> ", timeout=5)
        assert "Pipeline stage failed." in output and "pipeline PASS" not in output, output

    # Exceed both the pipe pool and the task table to detect leaked slots.
    for _ in range(20):
        vm.send(f"{producer} | {consumer}")
        output = vm.expect("xura> ", timeout=5)
        assert "\npipeline PASS\r\n" in output and "failed" not in output, output

    vm.send("run /c_exec_args.elf")
    output = vm.expect("xura> ", timeout=5)
    assert "parent observed execve" in output, output


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qemu", default="qemu-system-x86_64")
    parser.add_argument("--iso", type=Path, default=ROOT / "build/xuraos-0.12.0-x86_64.iso")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="xuraos-pipes-") as temp:
        disk = Path(temp) / "disk.img"
        with disk.open("wb") as file:
            file.truncate(16 * 1024 * 1024)
        with socket.socket() as reservation:
            reservation.bind(("127.0.0.1", 0))
            port = reservation.getsockname()[1]
        address = f"tcp:127.0.0.1:{port},server=on,wait=off"
        with VirtualMachine(args.qemu, disk, args.iso.resolve(), monitor=address) as vm:
            with socket.create_connection(("127.0.0.1", port), timeout=5) as monitor:
                monitor_command(monitor)
                check(vm, monitor)
    print("PASS: Ctrl+C, blocking pipes, EOF, failure recovery, and repeated child reaping.")


if __name__ == "__main__":
    main()
