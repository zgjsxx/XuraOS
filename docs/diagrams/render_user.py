"""Render the Ring 3 tutorial figures."""

from render_bios import (Figure, WHITE, NAVY, MUTED, LINE, BG, BLUE, BLUE_LIGHT,
                         TEAL, TEAL_LIGHT, PURPLE, PURPLE_LIGHT, ORANGE, ORANGE_LIGHT)


def address_spaces():
    f = Figure(1440, 660, "同一个虚拟地址，为什么能存两份数据？",
               "两个用户进程各自拥有顶级页表。调度器切换 CR3，CPU 随之改变地址翻译路径。", WHITE)
    for x, name, root, color, fill in [(65, "进程 A", "0x207000", BLUE, BLUE_LIGHT),
                                       (780, "进程 B", "0x212000", TEAL, TEAL_LIGHT)]:
        f.rect(x, 165, x+595, 248, fill, color, radius=0)
        f.text(x+25, 190, name, 25, color, True)
        f.text(x+195, 192, "CR3 = " + root, 25, color, True, True)
        f.arrow([(x+300, 253), (x+300, 291)], color, 3)
        f.rect(x, 297, x+595, 387, WHITE, color, radius=0)
        f.center((x, 297, x+595, 341), "PML4[1] → PDPT[0] → PD[0] → PT[1]", 22, color, True, True)
        f.center((x, 341, x+595, 387), "用户数据页  0x8000001000", 23, color, True)
        f.arrow([(x+300, 391), (x+300, 428)], color, 3)
        f.rect(x, 434, x+595, 511, fill, color, radius=0)
        f.center((x, 434, x+595, 511), "独立物理页，保存" + name + "的 PID", 24, color, True)
    f.rect(65, 549, 1375, 620, PURPLE_LIGHT, PURPLE, radius=0)
    f.center((65, 549, 1375, 620), "两个根的 PML4[0] 指向同一套内核映射，U/S = 0，Ring 3 无权访问。", 23, PURPLE, True)
    f.save("user-address-spaces.png")


def layout():
    f = Figure(1440, 620, "用户程序的虚拟内存布局",
               "基址 0x8000000000。左侧给出每一段的起点，右侧给出相对基址的字节偏移。", WHITE)
    rows = [
        ("0x8000000000", "代码和字符串", "用户可读、可执行", "+0x0000", BLUE, BLUE_LIGHT),
        ("0x8000001000", "数据页", "用户可读写", "+0x1000", TEAL, TEAL_LIGHT),
        ("0x8000002000", "保护页", "未映射", "+0x2000", ORANGE, ORANGE_LIGHT),
        ("0x8000003000", "用户栈", "向低地址增长", "+0x3000", PURPLE, PURPLE_LIGHT),
        ("0x8000004000", "动态内存", "最多 16 页，按需映射", "+0x4000", TEAL, TEAL_LIGHT),
    ]
    for i,(addr, title, detail, offset, color, fill) in enumerate(rows):
        y = 160 + i*74
        f.text(65, y+20, addr, 23, color, True, True)
        f.rect(355, y, 1125, y+68, fill, color, radius=0)
        f.text(385, y+17, title, 24, color, True)
        f.text(750, y+20, detail, 22, color)
        f.text(1190, y+20, offset, 23, color, True, True)
    f.text(65, 550, "起始 RSP = 0x8000004000。第一次 pushq 先减 8，写入 0x8000003FF8。", 23, NAVY, True)
    f.text(65, 588, "每页 4 KiB。动态区在图中缩短，末尾边界为 0x8000014000。", 20, MUTED)
    f.save("user-memory-layout.png")


def syscall():
    f = Figure(1440, 610, "用户程序怎样请求内核打印一行文字？",
               "系统调用使用 int 0x81。进入内核和返回用户态时，CPU 会切换栈和权限级别。", WHITE)
    f.rect(65, 165, 1375, 302, BLUE_LIGHT, BLUE, radius=0)
    f.text(88, 180, "Ring 3  ·  用户栈", 24, BLUE, True)
    f.text(88, 231, "RAX = 1，RDI = 字符串地址，RSI = 长度", 22, BLUE, True)
    f.text(605, 231, "int 0x81", 24, BLUE, True, True)
    f.text(1050, 231, "RAX = 19，继续执行", 22, BLUE, True)
    f.arrow([(745, 245), (800, 245), (800, 350)], PURPLE, 4)
    f.text(815, 314, "TSS.RSP0", 22, PURPLE, True, True)
    f.rect(65, 360, 1375, 490, TEAL_LIGHT, TEAL, radius=0)
    f.text(88, 377, "Ring 0  ·  当前进程的内核栈", 24, TEAL, True)
    f.text(88, 430, "保存用户现场", 22, TEAL, True)
    f.arrow([(247, 445), (320, 445)], TEAL, 3)
    f.text(345, 430, "检查地址和长度，复制文字", 22, TEAL, True)
    f.arrow([(635, 445), (720, 445)], TEAL, 3)
    f.text(750, 430, "打印并写回 RAX", 22, TEAL, True)
    f.arrow([(940, 445), (1030, 445)], TEAL, 3)
    f.text(1065, 430, "iretq", 24, TEAL, True, True)
    f.arrow([(1155, 416), (1155, 312)], PURPLE, 4)
    f.text(65, 540, "用户程序只提供字符串的位置。内核检查整段内存后，才把内容交给控制台。", 24, NAVY, True)
    f.save("user-syscall.png")


if __name__ == "__main__":
    address_spaces()
    layout()
    syscall()
