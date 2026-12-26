"""Render the XuraFS and ELF diagrams."""

from render_bios import (Figure, WHITE, NAVY, MUTED, LINE, BLUE, BLUE_LIGHT,
                         TEAL, TEAL_LIGHT, PURPLE, PURPLE_LIGHT, ORANGE, ORANGE_LIGHT)


def directory():
    f = Figure(1440, 660, "一个扇区如何记录 15 个文件或目录？",
               "每份目录占 512 字节。前 32 字节是头部，后面每个目录项占 32 字节。", WHITE)
    for i in range(16):
        x = 65 + i * 82
        color, fill = (BLUE, BLUE_LIGHT) if not i else (TEAL, TEAL_LIGHT)
        f.rect(x, 205, x+82, 266, fill, color, radius=0)
        f.center((x, 205, x+82, 266), str(i) if i else "头部", 20, color, True)
        if i in (0, 1, 2, 3, 14):
            f.text(x, 173, f"0x{i*32:03X}", 18, MUTED, mono=True)
    f.text(1377, 173, "0x200", 18, MUTED, mono=True, anchor="rt")
    f.arrow([(188, 268), (188, 315)], TEAL, 3)
    f.text(65, 332, "放大第 1 项（hello.elf），下面的偏移从这个目录项的起点算起", 24, bold=True)
    cells = [
        ("+0x00", "文件名", "23 B", BLUE, BLUE_LIGHT),
        ("+0x17", "父目录", "1 B", TEAL, TEAL_LIGHT),
        ("+0x18", "长度", "2 B", ORANGE, ORANGE_LIGHT),
        ("+0x1A", "类型", "1 B", PURPLE, PURPLE_LIGHT),
        ("+0x1B", "数据区", "1 B", TEAL, TEAL_LIGHT),
        ("+0x1C", "CRC32", "4 B", BLUE, BLUE_LIGHT)
    ]
    for i, (offset, title, width, color, fill) in enumerate(cells):
        x = 65 + i * 220
        f.rect(x, 400, x+208, 531, fill, color, radius=0)
        f.center((x, 400, x+208, 445), offset, 21, color, True, True)
        f.center((x, 445, x+208, 487), title, 23, color, True)
        f.center((x, 487, x+208, 531), width, 20, MUTED, mono=True)
    f.text(65, 566, "第 1 项从扇区偏移 0x20 开始。长度字段的位置是 0x20 + 0x18 = 0x38。", 24, bold=True)
    f.text(65, 611, "下方字段为放大示意。父目录编号为 0 表示根目录，数据区编号为 0 或 1。", 22, MUTED)
    f.save("fs-directory.png")


def loading():
    f = Figure(1440, 630, "run hello.elf 怎样把文件变成一个进程？",
               "左侧是文件内偏移，右侧是用户虚拟地址。两边使用不同的起点。", WHITE)
    f.text(65, 167, "磁盘上的 hello.elf（320 字节）", 25, BLUE, True)
    f.text(844, 167, "进程自己的用户页表", 25, TEAL, True)
    for i, (title, offset, color, fill) in enumerate([
        ("ELF 文件头", "0x000–0x03F", BLUE, BLUE_LIGHT),
        ("两个程序头", "0x040–0x0AF", PURPLE, PURPLE_LIGHT),
        ("填充", "0x0B0–0x0FF", MUTED, WHITE),
        ("代码和字符串", "0x100–0x13F", TEAL, TEAL_LIGHT),
    ]):
        y = 220 + i * 75
        f.rect(65, y, 532, y+75, fill, color, radius=0)
        f.text(85, y+23, title, 23, color, True)
        f.text(315, y+25, offset, 21, color, True, True)
    for y, title, address, detail, color, fill in [
        (220, "代码页 · RX", "0x8000000000", "从文件偏移 0x100 复制 64 字节", BLUE, BLUE_LIGHT),
        (388, "数据页 · RW", "0x8000001000", "文件中没有数据，整页清零", TEAL, TEAL_LIGHT)
    ]:
        f.rect(844, y, 1375, y+132, fill, color, radius=0)
        f.text(867, y+18, title, 23, color, True)
        f.text(1125, y+19, address, 22, color, True, True)
        f.text(867, y+76, detail, 22, color)
    f.arrow([(540, 482), (654, 482), (654, 286), (836, 286)], BLUE, 4)
    f.arrow([(540, 332), (740, 332), (740, 454), (836, 454)], TEAL, 4)
    f.text(65, 570, "入口地址 RIP = 0x8000000000。调度器切换 CR3，执行 iretq，程序从 Ring 3 开始运行。", 23, NAVY, True)
    f.save("fs-elf-load.png")


if __name__ == "__main__":
    directory()
    loading()
