#!/usr/bin/env python3
"""Exercise E820 discovery, page allocation, mappings and heap reuse in QEMU."""

import argparse
from pathlib import Path
import re
import tempfile

from smoke import ROOT, VirtualMachine


def read_stats(vm):
    vm.send("mem")
    output = vm.expect("xura> ")
    stats = {
        key: int(re.search(key + r": (\d+)", output).group(1))
        for key in ("E820 entries", "Usable pages", "Free pages", "Allocated pages")
    }
    for key in ("Managed address limit", "Page bitmap base"):
        stats[key] = int(re.search(key + r": (0x[0-9a-f]+)", output).group(1), 16)
    return stats


def expected_pages(memory_map, stats):
    # Derive the available page count independently from the firmware ranges.
    entries = re.findall(r"^(0x[0-9a-f]+)\s+(0x[0-9a-f]+)\s+([^\r\n]+)",
                         memory_map, re.MULTILINE)
    ranges = [(int(base, 16), int(length, 16), kind.strip())
              for base, length, kind in entries if "(ignored)" not in kind]
    page_size = 4096
    cap = 64 << 30
    limit = max(min(base + length, cap) // page_size * page_size
                for base, length, kind in ranges if kind == "usable" and base < cap)
    assert stats["Managed address limit"] == limit
    pages = bytearray(limit // page_size)
    for base, length, kind in ranges:
        if kind == "usable" and base < limit:
            first = (base + page_size - 1) // page_size
            end = min(base + length, limit) // page_size
            if first < end:
                pages[first:end] = b"\x01" * (end - first)
    for base, length, kind in ranges:
        if kind != "usable" and base < limit:
            first = base // page_size
            end = (min(base + length, limit) + page_size - 1) // page_size
            pages[first:end] = b"\x00" * (end - first)
    pages[:512] = b"\x00" * 512
    bitmap_pages = (2 * ((len(pages) + 7) // 8) + page_size - 1) // page_size
    bitmap_start = stats["Page bitmap base"] // page_size
    assert sum(pages[bitmap_start:bitmap_start + bitmap_pages]) == bitmap_pages
    pages[bitmap_start:bitmap_start + bitmap_pages] = b"\x00" * bitmap_pages
    return sum(pages)


def check_memory(qemu, disk, iso, ram):
    print(f"\nTesting {ram} MiB of virtual RAM")
    with VirtualMachine(qemu, disk, iso, memory=f"{ram}M") as vm:
        vm.expect("Memory ready: PMM, VMM and kernel heap")
        vm.expect("xura> ")
        initial = read_stats(vm)
        assert initial["E820 entries"] > 1
        assert initial["Usable pages"] == initial["Free pages"]
        assert initial["Allocated pages"] == 0
        vm.send("memmap")
        output = vm.expect("xura> ")
        assert "usable" in output and "reserved" in output
        assert initial["Usable pages"] == expected_pages(output, initial)
        assert 0 < initial["Usable pages"] <= min(ram * 256, 1 << 24)
        for _ in range(3):
            vm.send("memtest")
            vm.expect("PMM allocation/release: PASS")
            vm.expect("VMM map/unmap: PASS")
            vm.expect("Kernel heap allocation/reuse: PASS")
            if ram >= 4096 and initial["Managed address limit"] > 1 << 32:
                vm.expect("RAM above 4 GiB: PASS")
            vm.expect("Memory self-test passed.")
            vm.expect("xura> ")
            assert read_stats(vm) == initial, "Memory test leaked physical pages"
        vm.command("break", "Breakpoint returned.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qemu", default="qemu-system-x86_64")
    parser.add_argument("--iso", type=Path, default=ROOT / "build/xuraos-0.10.0-x86_64.iso")
    parser.add_argument("--ram", type=int, nargs="+", default=[32, 128, 256],
                        help="RAM sizes in MiB (default: 32 128 256)")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="xuraos-memory-test-") as temp:
        disk = Path(temp) / "disk.img"
        with disk.open("wb") as file:
            file.truncate(16 * 1024 * 1024)
        for ram in args.ram:
            check_memory(args.qemu, disk, args.iso.resolve(), ram)
    print("\nPASS: E820 map, PMM, VMM and heap across all tested RAM sizes.")


if __name__ == "__main__":
    main()
