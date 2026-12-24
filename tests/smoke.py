#!/usr/bin/env python3
"""Exercise ISO boot, disk installation, disk boot and persistent storage in QEMU."""

import argparse
from pathlib import Path
import queue
import subprocess
import tempfile
import threading
import time

ROOT = Path(__file__).resolve().parents[1]


class VirtualMachine:
    def __init__(self, qemu, disk, iso=None, monitor="none", memory="32M"):
        options = [
            qemu, "-machine", "pc", "-cpu", "qemu64", "-m", memory, "-display", "none",
            "-monitor", monitor, "-serial", "stdio", "-no-reboot",
            "-drive", f"file={disk},format=raw,if=ide,index=0",
        ]
        options.extend(["-cdrom", str(iso), "-boot", "d"] if iso else ["-boot", "c"])
        self.process = subprocess.Popen(
            options, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, bufsize=0,
        )
        self.output = queue.Queue()
        self.pending = bytearray()
        self.reader = threading.Thread(target=self.read_output, daemon=True)
        self.reader.start()

    def read_output(self):
        while data := self.process.stdout.read(1):
            self.output.put(data)
        self.output.put(None)

    def expect(self, text, timeout=30):
        expected = text.encode()
        deadline = time.monotonic() + timeout
        while expected not in self.pending:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise AssertionError(f"Timed out waiting for {text!r}. Received: {self.pending!r}")
            try:
                data = self.output.get(timeout=remaining)
            except queue.Empty as exc:
                raise AssertionError(f"Timed out waiting for {text!r}. Received: {self.pending!r}") from exc
            if data is None:
                raise AssertionError(f"QEMU exited waiting for {text!r}. Received: {self.pending!r}")
            self.pending.extend(data)
        end = self.pending.index(expected) + len(expected)
        received = self.pending[:end].decode(errors="replace")
        print(received, end="", flush=True)
        del self.pending[:end]
        return received

    def send(self, command):
        for character in (command + "\n").encode():
            self.process.stdin.write(bytes((character,)))
            self.process.stdin.flush()
            time.sleep(0.002)

    def command(self, command, expected):
        self.send(command)
        self.expect(expected)
        self.expect("xura> ")

    def __enter__(self):
        return self

    def __exit__(self, *_):
        if self.process.poll() is None:
            self.process.terminate()
            self.process.wait(timeout=10)
        self.process.stdin.close()
        self.process.stdout.close()
        self.reader.join(timeout=2)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qemu", default="qemu-system-x86_64")
    parser.add_argument("--iso", type=Path, default=ROOT / "build/xuraos-0.4.0-x86_64.iso")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="xuraos-test-") as temp:
        disk = Path(temp) / "disk.img"
        with disk.open("wb") as file:
            file.truncate(16 * 1024 * 1024)
        with VirtualMachine(args.qemu, disk, args.iso.resolve()) as vm:
            vm.expect("XuraOS 0.4.0 | x86-64")
            vm.expect("Live ISO session")
            vm.expect("Interrupts ready: PIT and PS/2 keyboard")
            vm.expect("Memory ready: PMM, VMM and kernel heap")
            vm.expect("xura> ")
            vm.command("version", "XuraOS 0.4.0 (x86-64 long mode)")
            vm.command("break", "Breakpoint returned.")
            vm.command("help", "Install XuraOS to a blank IDE disk")
            vm.command("disk", "Primary IDE disk: 16 MiB")
            vm.send("install")
            vm.expect("Type YES to continue: ")
            vm.send("NO")
            vm.expect("Installation cancelled.")
            vm.expect("xura> ")
            vm.send("install")
            vm.expect("Type YES to continue: ")
            vm.send("YES")
            vm.expect("Installation complete.", timeout=60)
            vm.expect("xura> ")
        with VirtualMachine(args.qemu, disk) as vm:
            vm.expect("XuraOS 0.4.0 | x86-64")
            vm.expect("Installed disk session")
            vm.expect("Memory ready: PMM, VMM and kernel heap")
            vm.expect("xura> ")
            vm.command("note XuraOS persistent storage", "Note saved.")
        with VirtualMachine(args.qemu, disk) as vm:
            vm.expect("Installed disk session")
            vm.expect("xura> ")
            vm.command("note", "XuraOS persistent storage")
            vm.send("shutdown")
            vm.process.wait(timeout=10)
        occupied_disk = Path(temp) / "occupied.img"
        with occupied_disk.open("wb") as file:
            file.truncate(16 * 1024 * 1024)
            file.seek(512)
            file.write(b"existing data")
        with VirtualMachine(args.qemu, occupied_disk, args.iso.resolve()) as vm:
            vm.expect("Live ISO session")
            vm.expect("xura> ")
            vm.command("install", "Target install area contains data. Installation refused.")
        with occupied_disk.open("rb") as file:
            file.seek(512)
            assert file.read(13) == b"existing data"
        print("\nPASS: ISO boot, installation, disk boot, persistent storage and shutdown.")


if __name__ == "__main__":
    main()
