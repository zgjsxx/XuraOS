#!/usr/bin/env python3
"""Verify the PIT, PS/2 interrupt input and CPU exception handlers in QEMU."""

import argparse
from pathlib import Path
import re
import socket
import tempfile
import time

from smoke import ROOT, VirtualMachine


def read_counts(vm):
    vm.send("irq")
    result = vm.expect("xura> ")
    return (
        int(re.search(r"IRQ0 timer ticks: (\d+)", result).group(1)),
        int(re.search(r"IRQ1 keyboard interrupts: (\d+)", result).group(1)),
    )


def monitor_command(monitor, command=None):
    if command is not None:
        monitor.sendall((command + "\n").encode())
    result = bytearray()
    while b"(qemu) " not in result:
        chunk = monitor.recv(4096)
        if not chunk:
            raise AssertionError("QEMU monitor disconnected")
        result.extend(chunk)
    return result.decode(errors="replace")


def check_interrupts(qemu, disk, iso):
    with socket.socket() as reservation:
        reservation.bind(("127.0.0.1", 0))
        port = reservation.getsockname()[1]
    address = f"tcp:127.0.0.1:{port},server=on,wait=off"
    with VirtualMachine(qemu, disk, iso, monitor=address) as vm:
        vm.expect("Interrupts ready: PIT and PS/2 keyboard")
        vm.expect("xura> ")
        first_ticks, first_keys = read_counts(vm)
        time.sleep(0.35)
        second_ticks, _ = read_counts(vm)
        assert second_ticks > first_ticks, "PIT interrupts did not increase"
        with socket.create_connection(("127.0.0.1", port), timeout=5) as monitor:
            monitor_command(monitor)
            # Send real virtual PS/2 key presses, rather than using serial input.
            for key in ("e", "c", "h", "o", "spc", "shift-i", "r", "q",
                        "backspace", "q", "ret"):
                response = monitor_command(monitor, f"sendkey {key} 25")
                assert "invalid" not in response.lower(), response
                time.sleep(0.06)
            vm.expect("\r\nIrq\r\n")
            vm.expect("xura> ")
        _, last_keys = read_counts(vm)
        assert last_keys > first_keys, "PS/2 keyboard events did not generate IRQ1"
        time.sleep(1.1)
        vm.send("uptime")
        result = vm.expect("xura> ")
        assert int(re.search(r"Uptime: (\d+) seconds", result).group(1)) >= 1
        vm.command("break", "Breakpoint returned.")
        vm.command("version", "XuraOS 0.10.0 (x86-64 long mode)")


def check_fault(qemu, disk, iso, command, expected, error=0, address=None):
    with VirtualMachine(qemu, disk, iso) as vm:
        vm.expect("xura> ")
        vm.send(command)
        vm.expect(expected)
        vm.expect("RIP=0x")
        vm.expect(f"error=0x{error:016x}")
        if address is not None:
            vm.expect(f"CR2=0x{address:016x}")
        vm.expect("System halted. Reset the machine to restart.")
        time.sleep(0.1)
        assert vm.process.poll() is None, "Exception reset or terminated QEMU"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qemu", default="qemu-system-x86_64")
    parser.add_argument("--iso", type=Path, default=ROOT / "build/xuraos-0.10.0-x86_64.iso")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="xuraos-irq-test-") as temp:
        disk = Path(temp) / "disk.img"
        with disk.open("wb") as file:
            file.truncate(16 * 1024 * 1024)
        iso = args.iso.resolve()
        check_interrupts(args.qemu, disk, iso)
        check_fault(args.qemu, disk, iso, "fault divide", "Exception #0: Divide Error")
        check_fault(args.qemu, disk, iso, "fault ud", "Exception #6: Invalid Opcode")
        check_fault(args.qemu, disk, iso, "fault page", "Exception #14: Page Fault",
                    error=2, address=0x1000000000)
    print("\nPASS: PIT, PS/2 keyboard IRQ, recoverable breakpoint and fatal exceptions.")


if __name__ == "__main__":
    main()
