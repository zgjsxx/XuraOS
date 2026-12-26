#!/usr/bin/env python3
"""Check shell navigation, redirection, and editing on serial and PS/2."""

import argparse
from pathlib import Path
import socket
import tempfile
import time

from interrupts import monitor_command
from smoke import ROOT, VirtualMachine


def command(vm, line, prompt="xura> "):
    vm.send(line)
    return vm.expect(prompt)


def check_keyboard(vm, monitor):
    def keys(*sequence):
        for key in sequence:
            monitor_command(monitor, f"sendkey {key} 25")
            time.sleep(0.05)
        return vm.expect("xura> ")

    assert "\r\nkeyboard\r\n" in command(vm, "echo keyboard")
    assert "\r\nkeyboard\r\n" in keys("up", "ret")
    assert "\r\nkeyboarD\r\n" in keys("up", "left", "delete", "shift-d", "ret")
    assert "\r\nkeyboard\r\n" in keys("up", "up", "ret")
    assert "^C" in keys("a", "b", "ctrl-c")
    assert "Unknown command" not in keys("up", "down", "ret")


def check_shell(qemu, disk, iso):
    with VirtualMachine(qemu, disk, iso) as vm:
        vm.expect("xura> ")
        vm.command("pwd", "\r\n/\r\n")
        vm.command("./hello.elf", "Hello from Ring 3!")
        vm.command("echo text > a.txt", "Live ISO is read-only.")
        vm.send("install")
        vm.expect("Type YES to continue: ")
        vm.command("\x1b[A", "Installation cancelled.")
        vm.send("install")
        vm.expect("Type YES to continue: ")
        vm.command("YES", "Installation complete.")
    with socket.socket() as reservation:
        reservation.bind(("127.0.0.1", 0))
        port = reservation.getsockname()[1]
    address = f"tcp:127.0.0.1:{port},server=on,wait=off"
    with VirtualMachine(qemu, disk, monitor=address) as vm:
        vm.expect("xura> ")
        vm.command("mkdir work", "OK")
        prompt = "xura:/work> "
        command(vm, "cd work", prompt)
        assert "\r\n/work\r\n" in command(vm, "pwd", prompt)
        assert "Directory in use." in command(vm, "rm /work", prompt)
        assert "Directory not found." in command(vm, "cd missing", prompt)
        assert "OK" in command(vm, 'echo "one > two" > a.txt', prompt)
        assert "OK" in command(vm, "echo line two >> a.txt", prompt)
        assert "one > two\r\nline two\r\n" in command(vm, "cat ./a.txt", prompt)
        assert "OK" in command(vm, "cp ../pid.elf ./p", prompt)
        assert "User PID 2 exited with status 0." in command(vm, "./p", prompt)
        assert "Hello from Ring 3!" in command(vm, "run", prompt)
        assert "OK" in command(vm, "mkdir sub", prompt)
        command(vm, "cd sub", "xura:/work/sub> ")
        assert "one > two" in command(vm, "cat ../a.txt", "xura:/work/sub> ")
        command(vm, "cd ../..")
        vm.command("ls work", "sub/")
        vm.command("echo ab\x1b[DX", "\r\naXb\r\n")
        vm.command("echo dra\x1b[A\x1b[Bft", "\r\ndraft\r\n")
        vm.command("echo bad\x15echo clean", "\r\nclean\r\n")
        vm.command("echo wrong\x1b[H\x1b[C\x1b[3~c\x1b[F!", "\r\nwrong!\r\n")
        vm.command("history", "echo draft")
        with socket.create_connection(("127.0.0.1", port), timeout=5) as monitor:
            monitor_command(monitor)
            check_keyboard(vm, monitor)
    with VirtualMachine(qemu, disk) as vm:
        vm.expect("xura> ")
        vm.command("cat /work/a.txt", "one > two\r\nline two\r\n")
        vm.command("/work/p", "User PID 2 exited with status 0.")
        vm.command("pwd", "\r\n/\r\n")
        assert "keyboard" not in command(vm, "history")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qemu", default="qemu-system-x86_64")
    parser.add_argument("--iso", type=Path, default=ROOT / "build/xuraos-0.10.0-x86_64.iso")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="xuraos-shell-") as temp:
        disk = Path(temp) / "disk.img"
        with disk.open("wb") as file:
            file.truncate(16 * 1024 * 1024)
        check_shell(args.qemu, disk, args.iso.resolve())
    print("PASS: shell paths, redirection, history, keyboard input and disk persistence.")


if __name__ == "__main__":
    main()
