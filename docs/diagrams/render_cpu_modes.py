"""Render introductory x86 CPU-mode figures using Pillow."""

from render_bios import (
    Figure, WHITE, BG, NAVY, MUTED, LINE,
    BLUE, BLUE_LIGHT, TEAL, TEAL_LIGHT, ORANGE, ORANGE_LIGHT,
    PURPLE, PURPLE_LIGHT,
)


def address_paths():
    f = Figure(1440, 630, background=WHITE)
    rows = [
        (35, "实模式", BLUE, BLUE_LIGHT,
         "段值 0x1000", "偏移 0x0400", "段值 × 16 + 偏移",
         "物理地址 0x10400"),
        (230, "32 位保护模式（未开启分页）", PURPLE, PURPLE_LIGHT,
         "DS = 0x10", "偏移 0x10400", "GDT 段基址 0 + 偏移",
         "线性 = 物理 0x10400"),
        (425, "64 位模式（XuraOS 初始页表）", TEAL, TEAL_LIGHT,
         "地址 0x10400", "", "查询页表",
         "物理地址 0x10400"),
    ]
    for y, title, accent, fill, top, bottom, action, result in rows:
        f.text(64, y, title, 29, accent, bold=True)
        f.rect(65, y+52, 370, y+146, fill, accent, radius=0)
        if bottom:
            f.center((65, y+54, 370, y+100), top, 23, accent, True)
            f.center((65, y+99, 370, y+145), bottom, 22)
        else:
            f.center((65, y+52, 370, y+146), top, 24, accent, True)
        f.arrow([(374, y+99), (485, y+99)], accent, 4)
        f.rect(494, y+52, 932, y+146, WHITE, accent, radius=0)
        f.center((494, y+52, 932, y+146), action, 24, accent, True)
        f.arrow([(936, y+99), (1047, y+99)], accent, 4)
        f.rect(1055, y+52, 1376, y+146, fill, accent, radius=0)
        f.center((1055, y+52, 1376, y+146), result, 23, accent, True)
        if y != rows[-1][0]:
            f.line([(65, y+173), (1376, y+173)], LINE, 2)
    f.save("cpu-mode-address-paths.png")


def selector_lookup():
    f = Figure(1440, 655, background=WHITE)
    f.text(70, 30, "DS 寄存器中的 0x10 到底表示什么？", 31, bold=True)
    f.text(70, 81, "0x10 = 0000 0000 0001 0000（二进制）", 24, color=MUTED)
    left, cell = 72, 81
    bits = f"{0x10:016b}"
    for i, bit in enumerate(bits):
        x = left + i * cell
        hue, fill = (BLUE, BLUE_LIGHT) if i < 13 else (
            (PURPLE, PURPLE_LIGHT) if i == 13 else (TEAL, TEAL_LIGHT)
        )
        f.text(x+cell/2, 138, str(15-i), 18, color=MUTED, mono=True, anchor="mm")
        f.segment(x, 157, x+cell-2, 216, fill, hue)
        f.center((x, 157, x+cell-2, 216), bit, 26, hue, bold=True, mono=True)
    f.text(left + 13*cell/2, 235, "索引 = 2", 24, BLUE, bold=True, anchor="mt")
    f.text(left + 13.5*cell, 235, "TI=0", 21, PURPLE, mono=True, anchor="mt")
    f.text(left + 15*cell, 235, "RPL=0", 21, TEAL, mono=True, anchor="mt")
    f.text(74, 307, "GDTR 保存 GDT 的内存位置", 22, color=MUTED)
    f.text(69, 369, "GDTR.base", 20, color=MUTED, mono=True)
    f.arrow([(263, 378), (348, 378)], MUTED, 3)
    rows = [
        (350, "GDT[0]", "0x00", "空描述符", BG, MUTED),
        (421, "GDT[1]", "0x08", "32 位代码段，基址 0", BLUE_LIGHT, BLUE),
        (492, "GDT[2]", "0x10", "32 位数据段，基址 0", ORANGE_LIGHT, ORANGE),
    ]
    for y, label, offset, detail, fill, color in rows:
        f.rect(350, y, 1045, y+65, fill, color, radius=0)
        f.text(365, y+19, label, 22, color, bold=True, mono=True)
        f.text(503, y+19, offset, 22, color, mono=True)
        f.text(635, y+19, detail, 24, color, bold=True)
    f.arrow([(left+13*cell/2, 262), (left+13*cell/2, 281), (1069, 281),
             (1069, 524), (1049, 524)], ORANGE, 4)
    f.text(1090, 308, "定位第 2 项", 22, color=ORANGE, bold=True)
    f.text(1090, 354, "2 × 8 = 16", 25, ORANGE, mono=True)
    f.text(1090, 397, "字节偏移 0x10", 22, color=ORANGE)
    f.text(70, 598, "CPU 读取该描述符，得知数据段的基址是 0。因此段基址不再是 DS × 16。",
           24, bold=True)
    f.save("cpu-gdt-selector.png")


def descriptor_bytes():
    f = Figure(1440, 510, background=WHITE)
    f.text(66, 31, "XuraOS 的数据段描述符占 8 字节", 30, bold=True)
    f.text(66, 87, ".quad 0x00cf92000000ffff", 25, mono=True, color=MUTED)
    values = bytes.fromhex("ffff00000092cf00")
    left, cell = 70, 163
    labels = ["界限低位", "界限低位", "基址低位", "基址低位",
              "基址中位", "访问属性", "标志 / 界限", "基址高位"]
    for i, value in enumerate(values):
        color, fill = (BLUE, BLUE_LIGHT) if i in (0, 1, 6) else (
            (TEAL, TEAL_LIGHT) if i in (2, 3, 4, 7) else (PURPLE, PURPLE_LIGHT))
        if i == 6:
            color, fill = ORANGE, ORANGE_LIGHT
        x = left+i*cell
        f.text(x+cell/2, 143, f"偏移 {i}", 20, color=MUTED, anchor="mm")
        f.rect(x, 167, x+cell-5, 264, fill, color, radius=0)
        f.text(x+cell/2, 182, f"{value:02X}", 31, color, mono=True, bold=True, anchor="mt")
        f.text(x+cell/2, 230, labels[i], 20, color, anchor="mt")
    f.rect(70, 305, 460, 450, TEAL_LIGHT, TEAL, radius=0)
    f.text(91, 324, "段基地址", 24, TEAL, bold=True)
    f.text(91, 370, "0x00000000", 29, TEAL, mono=True)
    f.rect(485, 305, 885, 450, ORANGE_LIGHT, ORANGE, radius=0)
    f.text(506, 324, "有效界限（含末字节）", 22, ORANGE, bold=True)
    f.text(506, 370, "0xFFFFFFFF", 29, ORANGE, mono=True)
    f.text(506, 415, "G=1，按 4 KiB 粒度计算", 20)
    f.rect(910, 305, 1370, 450, PURPLE_LIGHT, PURPLE, radius=0)
    f.text(931, 324, "访问属性与标志", 24, PURPLE, bold=True)
    f.text(931, 371, "0x92：存在、可写数据段、DPL=0", 21)
    f.text(931, 415, "D/B=1，用作 SS 时采用 32 位栈", 19)
    f.text(70, 474, "数字在源码中的写法与内存中的字节顺序不同；x86 以小端序保存多字节数值。",
           22, MUTED)
    f.save("cpu-gdt-descriptor.png")


def segment_guard():
    f = Figure(1440, 510, background=WHITE)
    f.text(67, 30, "保护模式为什么叫“保护”模式？", 30, bold=True)
    f.text(67, 85, "假设某个数据段基址为 0x1000，允许的段内偏移是 0x00–0xFF。", 23, MUTED)
    f.text(70, 150, "允许访问的范围 0x1000–0x10FF", 23, TEAL, bold=True)
    f.rect(120, 203, 1120, 272, TEAL_LIGHT, TEAL, radius=0)
    f.rect(1120, 203, 1370, 272, BG, LINE, radius=0)
    f.text(120, 284, "0x1000", 20, mono=True)
    f.text(1120, 284, "0x1100", 20, mono=True, anchor="mt")
    good = 120 + 0x20 / 0x100 * 1000
    f.line([(good, 196), (good, 279)], TEAL, 3)
    f.arrow([(good, 326), (good, 277)], TEAL, 4)
    f.rect(67, 337, 668, 466, TEAL_LIGHT, TEAL, radius=0)
    f.text(89, 355, "访问偏移 0x20", 25, TEAL, bold=True)
    f.text(89, 405, "0x1000 + 0x20 = 0x1020，允许", 23)
    f.arrow([(1235, 326), (1235, 276)], ORANGE, 4)
    f.rect(735, 337, 1370, 466, ORANGE_LIGHT, ORANGE, radius=0)
    f.text(760, 355, "访问偏移 0x130", 25, ORANGE, bold=True)
    f.text(760, 405, "超过段界限，CPU 触发异常", 24)
    f.save("cpu-segment-protection.png")


def page_mapping():
    f = Figure(1440, 590, background=WHITE)
    f.text(65, 30, "页表把程序使用的地址对应到物理内存", 30, bold=True)
    f.text(65, 80, "下面使用两个 4 KiB 页演示地址转换，图中的映射是讲解用的假设。", 22, MUTED)
    f.text(275, 145, "虚拟地址空间", 26, BLUE, bold=True, anchor="mt")
    f.text(730, 145, "页表映射", 26, PURPLE, bold=True, anchor="mt")
    f.text(1191, 145, "物理内存", 26, TEAL, bold=True, anchor="mt")
    for x, y, title, fill, color in [
        (88, 205, "0x4000–0x4FFF", BLUE_LIGHT, BLUE),
        (88, 332, "0x5000–0x5FFF", BLUE_LIGHT, BLUE),
        (1009, 205, "0x2000–0x2FFF", TEAL_LIGHT, TEAL),
        (1009, 332, "0x9000–0x9FFF", TEAL_LIGHT, TEAL),
    ]:
        f.rect(x, y, x+352, y+98, fill, color, radius=0)
        f.center((x, y, x+352, y+98), title, 25, color, True, True)
    f.rect(567, 213, 896, 294, PURPLE_LIGHT, PURPLE, radius=0)
    f.center((567, 213, 896, 294), "0x4000 → 0x9000", 24, PURPLE, True, True)
    f.rect(567, 340, 896, 421, PURPLE_LIGHT, PURPLE, radius=0)
    f.center((567, 340, 896, 421), "0x5000 → 0x2000", 24, PURPLE, True, True)
    f.arrow([(444, 254), (560, 254)], PURPLE)
    f.arrow([(444, 381), (560, 381)], PURPLE)
    f.arrow([(899, 254), (950, 254), (950, 381), (1002, 381)], ORANGE, 4)
    f.arrow([(899, 381), (966, 381), (966, 254), (1002, 254)], TEAL, 4)
    f.rect(65, 470, 1375, 548, WHITE, ORANGE, radius=0)
    f.text(87, 488, "虚拟地址 0x402A", 24, ORANGE, bold=True)
    f.arrow([(402, 512), (515, 512)], ORANGE, 4)
    f.text(536, 488, "页内偏移 0x2A 不变", 24, ORANGE, bold=True)
    f.arrow([(867, 512), (955, 512)], ORANGE, 4)
    f.text(974, 488, "物理地址 0x902A", 24, ORANGE, bold=True)
    f.save("cpu-page-mapping.png")


def mode_transition():
    f = Figure(1440, 740, background=WHITE)
    f.rect(68, 32, 1372, 117, BLUE_LIGHT, BLUE, radius=0)
    f.text(89, 50, "16 位实模式", 30, BLUE, bold=True)
    f.text(1350, 55, "boot/boot.s", 24, BLUE, mono=True, anchor="rt")
    f.arrow([(720, 121), (720, 157)], BLUE, 4)
    f.rect(68, 161, 704, 316, WHITE, BLUE, radius=0)
    f.text(88, 180, "建立 GDT、加载 GDTR", 26, BLUE, bold=True)
    f.text(88, 229, "CR0.PE = 1", 27, BLUE, mono=True)
    f.text(88, 276, "远跳转到代码段 0x08", 23)
    f.rect(736, 161, 1372, 316, WHITE, BLUE, radius=0)
    f.text(758, 180, "初始化数据段和栈", 26, BLUE, bold=True)
    f.text(758, 229, "DS = 0x10", 27, BLUE, mono=True)
    f.text(758, 276, "跳到 0x10000 执行第二阶段", 23)
    f.arrow([(720, 321), (720, 352)], PURPLE, 4)
    f.rect(68, 356, 1372, 440, PURPLE_LIGHT, PURPLE, radius=0)
    f.text(89, 375, "32 位保护模式", 30, PURPLE, bold=True)
    f.text(1350, 380, "boot/long_mode.s", 24, PURPLE, mono=True, anchor="rt")
    f.arrow([(720, 444), (720, 475)], PURPLE, 4)
    f.rect(68, 479, 704, 624, WHITE, PURPLE, radius=0)
    f.text(88, 495, "创建页表，加载页表地址", 26, PURPLE, bold=True)
    f.text(88, 546, "CR4.PAE = 1", 25, PURPLE, mono=True)
    f.text(88, 586, "CR3 = 0x30000", 25, PURPLE, mono=True)
    f.rect(736, 479, 1372, 624, WHITE, PURPLE, radius=0)
    f.text(758, 495, "启用长模式和分页", 26, PURPLE, bold=True)
    f.text(758, 543, "EFER.LME = 1，CR0.PG = 1", 24, PURPLE)
    f.text(758, 585, "远跳转到 L=1 的 64 位代码段", 22)
    f.arrow([(720, 628), (720, 656)], TEAL, 4)
    f.rect(68, 660, 1372, 724, TEAL_LIGHT, TEAL, radius=0)
    f.text(89, 677, "64 位模式", 30, TEAL, bold=True)
    f.text(1350, 677, "kernel/entry.s · 0x10400", 24, TEAL, mono=True, anchor="rt")
    f.save("cpu-mode-transition.png")


if __name__ == "__main__":
    address_paths()
    selector_lookup()
    descriptor_bytes()
    segment_guard()
    page_mapping()
    mode_transition()
