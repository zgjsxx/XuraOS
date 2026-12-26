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


def check_reinstallation(qemu, disk, iso):
    with disk.open("r+b") as file:
        file.seek(66 * 512)
        file.write(b"outside system area")
    before = disk.read_bytes()
    with VirtualMachine(qemu, disk, iso) as vm:
        vm.expect("xura> ")
        vm.send("install")
        vm.expect("Type REINSTALL to continue: ")
        vm.command("YES", "Reinstallation cancelled.")
        vm.command("mem", "Allocated pages: 0")
    assert disk.read_bytes() == before, "Cancelled reinstall changed disk contents"

    with VirtualMachine(qemu, disk, iso) as vm:
        vm.expect("xura> ")
        vm.send("install")
        vm.expect("Keep the note at sector 65.")
        vm.expect("Type REINSTALL to continue: ")
        vm.command("REINSTALL", "Reinstallation complete.")
        vm.command("mem", "Allocated pages: 0")
    after = disk.read_bytes()
    assert after[65 * 512:128 * 512] == before[65 * 512:128 * 512]
    assert after[191 * 512:] == before[191 * 512:], "Reinstall overwrote user data"
    with VirtualMachine(qemu, disk) as vm:
        vm.expect("XuraOS 0.10.0 | x86-64")
        vm.expect("Installed disk session")
        vm.expect("xura> ")
        vm.command("note", "XuraOS persistent storage")
        vm.command("run ", "Hello from Ring 3!")
        vm.command("install", "Already running from a hard disk.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qemu", default="qemu-system-x86_64")
    parser.add_argument("--iso", type=Path, default=ROOT / "build/xuraos-0.10.0-x86_64.iso")
    parser.add_argument("--legacy-iso", type=Path, help="Also upgrade an earlier XuraOS ISO")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="xuraos-test-") as temp:
        disk = Path(temp) / "disk.img"
        with disk.open("wb") as file:
            file.truncate(16 * 1024 * 1024)
        with VirtualMachine(args.qemu, disk, args.iso.resolve()) as vm:
            vm.expect("XuraOS 0.10.0 | x86-64")
            vm.expect("Live ISO session")
            vm.expect("Interrupts ready: PIT and PS/2 keyboard")
            vm.expect("Memory ready: PMM, VMM and kernel heap")
            vm.expect("Scheduler ready: round robin, 5 ticks")
            vm.expect("User mode ready: Ring 3 and int 0x81")
            vm.expect("xura> ")
            vm.command("version", "XuraOS 0.10.0 (x86-64 long mode)")
            vm.command("break", "Breakpoint returned.")
            vm.command("help", "Install or reinstall XuraOS on the primary IDE disk")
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
            vm.expect("XuraOS 0.10.0 | x86-64")
            vm.expect("Installed disk session")
            vm.expect("Memory ready: PMM, VMM and kernel heap")
            vm.expect("Scheduler ready: round robin, 5 ticks")
            vm.expect("xura> ")
            vm.command("tasktest", "Task self-test passed.")
            vm.command("run", "Hello from Ring 3!")
            vm.command("usertest", "User self-test passed.")
            vm.command("note XuraOS persistent storage", "Note saved.")
            vm.command("write saved.txt retained", "OK")
        with VirtualMachine(args.qemu, disk) as vm:
            vm.expect("Installed disk session")
            vm.expect("xura> ")
            vm.command("note", "XuraOS persistent storage")
            vm.send("shutdown")
            vm.process.wait(timeout=10)
        check_reinstallation(args.qemu, disk, args.iso.resolve())
        with VirtualMachine(args.qemu, disk) as vm:
            vm.expect("xura> ")
            vm.command("cat saved.txt", "\r\nretained\r\n")
        if args.legacy_iso:
            old_disk = Path(temp) / "legacy.img"
            with old_disk.open("wb") as file:
                file.truncate(16 * 1024 * 1024)
            with VirtualMachine(args.qemu, old_disk, args.legacy_iso.resolve()) as vm:
                vm.expect("xura> ")
                vm.send("install")
                vm.expect("Type YES to continue: ")
                vm.command("YES", "Installation complete.")
            with VirtualMachine(args.qemu, old_disk) as vm:
                vm.expect("Installed disk session")
                vm.expect("xura> ")
                vm.command("note XuraOS persistent storage", "Note saved.")
            # Pre-0.7 installations did not use the kernel extension area.
            if not any(old_disk.read_bytes()[128 * 512:191 * 512]):
                with old_disk.open("r+b") as file:
                    file.seek(128 * 512)
                    file.write(b"old data")
                before = old_disk.read_bytes()
                with VirtualMachine(args.qemu, old_disk, args.iso.resolve()) as vm:
                    vm.expect("xura> ")
                    vm.command("install", "Kernel extension area contains data.")
                assert old_disk.read_bytes() == before
                with old_disk.open("r+b") as file:
                    file.seek(128 * 512)
                    file.write(b"\0" * 512)
            check_reinstallation(args.qemu, old_disk, args.iso.resolve())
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
        # A marker and a boot signature alone do not identify a valid loader.
        with occupied_disk.open("r+b") as file:
            file.seek(440)
            file.write(b"XURAOS01")
            file.seek(510)
            file.write(b"\x55\xaa")
        before = occupied_disk.read_bytes()
        with VirtualMachine(args.qemu, occupied_disk, args.iso.resolve()) as vm:
            vm.expect("xura> ")
            vm.command("install", "Unrecognized XuraOS boot layout. Reinstallation refused.")
        assert occupied_disk.read_bytes() == before
        print("\nPASS: ISO boot, installation, reinstallation, disk boot, persistent storage and shutdown.")


if __name__ == "__main__":
    main()
