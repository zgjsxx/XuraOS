"""Render XuraOS task scheduling figures with the shared documentation style."""

from render_bios import (Figure, WHITE, NAVY, MUTED, LINE, BG,
                         BLUE, BLUE_LIGHT, TEAL, TEAL_LIGHT,
                         ORANGE, ORANGE_LIGHT, PURPLE, PURPLE_LIGHT)


def timeline():
    f = Figure(1440, 490, "一颗 CPU 如何轮流运行多个内核任务？",
               "假设 shell、任务 A 和任务 B 都处于就绪状态。每个时间片有 5 次 PIT 中断。", WHITE)
    colors = [("shell", BLUE, BLUE_LIGHT), ("A", TEAL, TEAL_LIGHT),
              ("B", PURPLE, PURPLE_LIGHT)]
    left, step = 285, 175
    for i in range(7):
        x = left + i * step
        f.line([(x, 190), (x, 379)], LINE, 2)
        f.text(x, 154, f"{i * 50} ms", 20, MUTED, mono=True, anchor="mt")
    for i, (label, color, fill) in enumerate(colors):
        y = 203 + i * 56
        f.text(65, y+12, label, 27, color, True)
        for slot in range(i, 6, 3):
            x = left + slot * step
            f.rect(x+3, y, x+step-3, y+47, fill, color, radius=0)
            f.center((x, y, x+step, y+47), "运行", 22, color, True)
    for i in range(6):
        f.arrow([(left+i*step+18, 386), (left+(i+1)*step-12, 386)], MUTED, 2)
    f.text(65, 429, "每次切换时保存当前任务的寄存器和栈位置，从下一个任务上次暂停的位置继续执行。", 24, bold=True)
    f.save("tasks-round-robin.png")


def stacks():
    f = Figure(1440, 710, "每个内核任务有自己的栈空间",
               "第一个动态任务占用槽位 1。地址区间的上界不包含在内，图中页面等高。", WHITE)
    left, right = 465, 1050
    f.text(65, 170, "虚拟地址（槽位 1）", 24, bold=True)
    pages = [("0x300000A000", "下一槽位起点", BG, MUTED),
             ("0x3000009000", "第 4 页（顶端 0x300000A000）", BLUE_LIGHT, BLUE),
             ("0x3000008000", "第 3 页", BLUE_LIGHT, BLUE),
             ("0x3000007000", "第 2 页", BLUE_LIGHT, BLUE),
             ("0x3000006000", "第 1 页", BLUE_LIGHT, BLUE),
             ("0x3000005000", "未映射保护页", ORANGE_LIGHT, ORANGE)]
    f.text(65, 230, pages[0][0], 22, MUTED, mono=True)
    f.line([(left, 243), (right, 243)], NAVY, 3)
    for i, (address, label, fill, color) in enumerate(pages[1:]):
        y = 243 + i * 73
        f.rect(left, y, right, y+73, fill, color, radius=0)
        f.center((left, y, right, y+73), label, 23, color, True)
        f.line([(left-14, y+73), (left, y+73)], MUTED, 2)
        f.text(65, y+61, address, 22, MUTED, mono=True)
    f.arrow([(1110, 267), (1110, 520)], TEAL, 4)
    f.text(1140, 314, "RSP", 25, TEAL, True, True)
    f.text(1140, 357, "栈向低地址", 23, TEAL)
    f.text(1140, 396, "方向增长", 23, TEAL)
    f.text(65, 641, "4 × 4096 = 16 KiB 栈内容；再预留 4 KiB 未映射保护页，因此每个槽位占 0x5000 字节。", 23, bold=True)
    f.save("tasks-stack-layout.png")


def contexts():
    f = Figure(1440, 670, "一次上下文切换，关键是换掉 RSP",
               "IRQ0 进入共同的汇编中断入口，两个任务的现场分别留在自己的栈里。", WHITE)
    left, right, width = 65, 1010, 365
    for x, label, color, fill in [(left, "任务 A 的栈", BLUE, BLUE_LIGHT), (right, "任务 B 的栈", TEAL, TEAL_LIGHT)]:
        f.text(x, 170, label, 27, color, True)
        for i, (detail, size) in enumerate([("r15 … rax（15 个寄存器）", "120 B"),
                                             ("vector / error", "16 B"),
                                             ("RIP / CS / RFLAGS", "24 B"),
                                             ("RSP / SS", "16 B")]):
            y = 220 + i*75
            f.rect(x,y,x+width,y+75,fill,color,radius=0)
            f.text(x+15,y+12,detail,22,color,True)
            f.text(x+15,y+43,size,20,MUTED,mono=True)
        f.text(x+15, 533, "共 176 字节中断现场", 22, color, True)
    f.rect(475, 220, 965, 330, BG, LINE, radius=0)
    f.center((475,220,965,270), "① 保存 A 的 frame 指针", 24, BLUE, True)
    f.center((475,270,965,330), "tasks[A].frame = RSP", 24, BLUE, True, True)
    f.arrow([(435,245),(470,245)], BLUE, 4)
    f.rect(475, 355, 965, 465, PURPLE_LIGHT, PURPLE, radius=0)
    f.center((475,355,965,405), "② 轮询就绪任务，选中 B", 24, PURPLE, True)
    f.center((475,405,965,465), "RAX = tasks[B].frame", 24, PURPLE, True, True)
    f.arrow([(720,332),(720,351)], PURPLE, 3)
    f.arrow([(970,420),(1005,420)], TEAL, 4)
    f.rect(475, 490, 965, 566, TEAL_LIGHT, TEAL, radius=0)
    f.center((475,490,965,566), "③ mov RAX, RSP → iretq", 23, TEAL, True, True)
    f.arrow([(720,468),(720,486)], TEAL, 3)
    f.text(65, 625, "A 的 RIP 和寄存器仍在 A 栈上。B 恢复自己的寄存器后，从 B 的 RIP 继续运行。", 24, bold=True)
    f.save("tasks-context-switch.png")


def lifecycle():
    f = Figure(1440, 585, "任务从创建到退出，会经历哪些状态？",
               "只有 READY 状态能被普通轮转调度选中；没有普通就绪任务时运行 idle。", WHITE)
    boxes = [(65, 200, 330, 292, "UNUSED", "空闲槽位", MUTED, BG),
             (410, 200, 685, 292, "READY", "等待 CPU", BLUE, BLUE_LIGHT),
             (790, 200, 1065, 292, "RUNNING", "正在执行", TEAL, TEAL_LIGHT),
             (1130, 200, 1375, 292, "EXITED", "等待回收", ORANGE, ORANGE_LIGHT),
             (790, 410, 1065, 502, "SLEEPING", "等待时钟", PURPLE, PURPLE_LIGHT)]
    for x0,y0,x1,y1,title,sub,color,fill in boxes:
        f.rect(x0,y0,x1,y1,fill,color,radius=0)
        f.center((x0,y0,x1,y0+49),title,26,color,True,True)
        f.center((x0,y0+49,x1,y1),sub,23,color,True)
    f.arrow([(334,246),(405,246)], MUTED, 3)
    f.text(370, 215, "创建", 20, MUTED, anchor="mt")
    f.arrow([(690,246),(785,246)], BLUE, 3)
    f.text(737, 215, "选中", 20, BLUE, anchor="mt")
    f.arrow([(1069,246),(1125,246)], ORANGE, 3)
    f.text(1098, 215, "退出", 20, ORANGE, anchor="mt")
    f.arrow([(927,296),(927,404)], PURPLE, 3)
    f.text(943, 342, "休眠", 21, PURPLE)
    f.arrow([(790,457),(550,457),(550,297)], PURPLE, 3)
    f.text(590, 414, "到达唤醒时间", 21, PURPLE)
    f.arrow([(927,196),(927,165),(550,165),(550,196)], TEAL, 3)
    f.text(740, 141, "时间片耗尽 / 主动让出", 20, TEAL, anchor="mt")
    f.arrow([(1253,296),(1253,549),(197,549),(197,297)], ORANGE, 3)
    f.text(660, 557, "在另一个任务的栈上回收物理页和页表，槽位可复用", 20, ORANGE, anchor="mt")
    f.save("tasks-lifecycle.png")


if __name__ == "__main__":
    timeline()
    stacks()
    contexts()
    lifecycle()
