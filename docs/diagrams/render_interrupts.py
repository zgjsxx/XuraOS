"""Render the figures for the XuraOS interrupt and exception tutorial."""

from render_bios import (
    Figure, WHITE, BG, NAVY, MUTED, LINE,
    BLUE, BLUE_LIGHT, TEAL, TEAL_LIGHT, ORANGE, ORANGE_LIGHT,
    PURPLE, PURPLE_LIGHT,
)


def interrupt_flow():
    f = Figure(1440, 620, background=WHITE)
    f.text(70, 28, "按一下键盘，CPU 会经历什么？", 30, bold=True)
    blocks = [
        (70, 337, "键盘", "产生 IRQ1", BLUE, BLUE_LIGHT),
        (406, 673, "8259 PIC", "转换为向量 0x21", ORANGE, ORANGE_LIGHT),
        (742, 1009, "CPU", "查找 IDT[33]", PURPLE, PURPLE_LIGHT),
        (1078, 1370, "中断处理程序", "读取键盘扫描码", TEAL, TEAL_LIGHT),
    ]
    for i, (x0, x1, title, subtitle, color, fill) in enumerate(blocks):
        f.rect(x0, 110, x1, 222, fill, color, radius=0)
        f.center((x0, 115, x1, 168), title, 26, color, True)
        f.center((x0, 170, x1, 218), subtitle, 22)
        if i:
            f.arrow([(blocks[i-1][1]+3, 165), (x0-8, 165)], color, 4)
    f.arrow([(1224, 226), (1224, 280)], TEAL, 4)
    f.rect(980, 290, 1370, 391, TEAL_LIGHT, TEAL, radius=0)
    f.center((980, 293, 1370, 340), "扫描码缓冲队列", 26, TEAL, True)
    f.center((980, 341, 1370, 389), "按下 A 键：0x1E", 22)
    f.rect(70, 290, 448, 391, WHITE, BLUE, radius=0)
    f.center((70, 293, 448, 340), "Shell 取出扫描码", 26, BLUE, True)
    f.center((70, 341, 448, 389), "转换为字符 a", 22)
    f.arrow([(973, 340), (457, 340)], BLUE, 4)
    f.text(716, 301, "中断处理返回后", 22, BLUE, bold=True, anchor="mt")
    f.line([(70, 427), (1370, 427)], LINE, 2)
    f.text(70, 458, "CPU 的执行顺序", 24, bold=True)
    x = [70, 432, 1000, 1370]
    for i, (text, color, fill) in enumerate([
        ("执行原来的程序", BLUE, BLUE_LIGHT),
        ("保存现场 → 处理 / EOI → IRETQ", ORANGE, ORANGE_LIGHT),
        ("继续原来的程序", BLUE, BLUE_LIGHT),
    ]):
        f.segment(x[i], 505, x[i+1], 570, fill, color)
        f.center((x[i], 505, x[i+1], 570), text, 23, color, True)
    f.save("irq-keyboard-flow.png")


def idt_layout():
    f = Figure(1440, 730, background=WHITE)
    f.text(70, 30, "CPU 如何通过 IDT 找到中断处理程序？", 31, bold=True)
    f.text(70, 85, "IDTR 指向 IDT。每个 64 位门描述符占 16 字节，索引就是中断向量号。", 22, MUTED)
    f.text(70, 158, "IDTR.base", 22, BLUE, mono=True, bold=True)
    f.arrow([(222, 170), (320, 170)], BLUE, 4)
    for i, (label, offset, info, color, fill) in enumerate([
        ("IDT[0]", "0x000", "除零异常", BLUE, BLUE_LIGHT),
        ("…", "", "其余异常", MUTED, BG),
        ("IDT[32]", "0x200", "定时器 IRQ0", TEAL, TEAL_LIGHT),
        ("IDT[33]", "0x210", "键盘 IRQ1", ORANGE, ORANGE_LIGHT),
        ("…", "", "至 IDT[255]", MUTED, BG),
    ]):
        y = 140+i*52
        f.rect(328, y, 1050, y+48, fill, color, radius=0)
        f.text(344, y+12, label, 21, color, mono=True, bold=True)
        f.text(524, y+12, offset, 21, color, mono=True)
        f.text(714, y+10, info, 22, color, bold=True)
    f.text(1080, 295, "向量 33", 24, ORANGE, bold=True)
    f.text(1080, 340, "33 × 16 = 0x210", 23, ORANGE, mono=True)
    f.arrow([(1080, 316), (1056, 316)], ORANGE, 4)
    f.text(70, 431, "放大 IDT[33]（16 字节）", 26, bold=True)
    start, cell = 70, 81
    fields = [(0,2,"入口低16位",BLUE,BLUE_LIGHT),
              (2,4,"选择子",TEAL,TEAL_LIGHT),
              (4,5,"IST",PURPLE,PURPLE_LIGHT),
              (5,6,"属性",ORANGE,ORANGE_LIGHT),
              (6,8,"入口中16位",BLUE,BLUE_LIGHT),
              (8,12,"入口高32位",BLUE,BLUE_LIGHT),
              (12,16,"保留",MUTED,BG)]
    for index in range(16):
        f.text(start+index*cell+cell/2, 486, f"{index:02X}", 18, MUTED, mono=True, anchor="mm")
    for a,b,text,color,fill in fields:
        rect=(start+a*cell,506,start+b*cell-2,574)
        f.rect(*rect,fill,color,radius=0)
        f.center(rect,text,19,color,True,mono=text=="IST")
    f.text(70, 618, "选择子 = 0x08，指向内核的 64 位代码段", 23, color=TEAL, bold=True)
    f.text(70, 661, "属性 = 0x8E，表示存在的 64 位中断门（特权级 0）", 23, ORANGE, bold=True)
    f.save("irq-idt-layout.png")


def pic_and_timer():
    f = Figure(1440, 650, background=WHITE)
    f.text(70, 30, "把硬件 IRQ 和 CPU 异常分开", 30, bold=True)
    f.text(70, 82, "前 32 个向量由 CPU 保留给异常；XuraOS 将传统 PIC 的 16 条 IRQ 映射到其后。", 22, MUTED)
    x0, y0 = 70, 144
    for a,b,title,color,fill in [
        (0,32,"CPU 异常 0–31",BLUE,BLUE_LIGHT),
        (32,40,"主 PIC",TEAL,TEAL_LIGHT),
        (40,48,"从 PIC",PURPLE,PURPLE_LIGHT),
    ]:
        x = lambda i: x0 + i/48*1300
        f.rect(x(a),y0,x(b),y0+69,fill,color,radius=0)
        f.center((x(a),y0,x(b),y0+69),title,25,color,True)
    for value in (0,32,40,48):
        xx=x0+value/48*1300
        f.line([(xx,218),(xx,233)],MUTED,2)
        f.text(xx,239,f"0x{value:02X}",20,MUTED,mono=True,anchor="rt" if value==48 else "lt")
    f.rect(70, 307, 671, 422, TEAL_LIGHT, TEAL, radius=0)
    f.text(91, 322, "PIT 定时器", 26, TEAL, bold=True)
    f.text(91, 364, "IRQ 0  →  0x20（向量 32）", 24)
    f.rect(769, 307, 1370, 422, ORANGE_LIGHT, ORANGE, radius=0)
    f.text(790, 322, "PS/2 键盘", 26, ORANGE, bold=True)
    f.text(790, 364, "IRQ 1  →  0x21（向量 33）", 24)
    f.text(70, 460, "PIT 约每 10 ms 产生一次中断", 26, bold=True)
    f.line([(90, 549),(1350, 549)],MUTED,2)
    for i in range(6):
        xx=90+i*249
        f.line([(xx, 549),(xx, 498)],TEAL,4)
        f.draw.ellipse((xx-5,493,xx+5,503),fill=TEAL)
        f.text(xx, 564, f"{i*10} ms", 20, MUTED, mono=True,
               anchor="lt" if i==0 else "mt")
    f.text(1370, 615, "1193182 ÷ 11932 ≈ 100 Hz", 23, TEAL, bold=True, anchor="rt")
    f.save("irq-pic-timer.png")


def stack_frame():
    f = Figure(1440, 710, background=WHITE)
    f.text(70, 30, "中断处理程序在栈上保存了什么？", 30, bold=True)
    f.text(70, 81, "栈向低地址增长。进入 C 处理程序之前，汇编入口将栈整理为统一的格式。", 23, MUTED)
    # Offsets relative to the saved frame passed to interrupt_dispatch().
    items = [
        (0x00, "15 个通用寄存器", "R15 … RAX（120 字节）", BLUE, BLUE_LIGHT, 126),
        (0x78, "向量号", "例如 33", PURPLE, PURPLE_LIGHT, 55),
        (0x80, "错误码", "CPU 提供或汇编补 0", PURPLE, PURPLE_LIGHT, 55),
        (0x88, "RIP", "CPU 保存的返回地址", ORANGE, ORANGE_LIGHT, 55),
        (0x90, "CS", "原来的代码段", ORANGE, ORANGE_LIGHT, 55),
        (0x98, "RFLAGS", "原来的标志寄存器", ORANGE, ORANGE_LIGHT, 55),
        (0xA0, "RSP / SS", "原来的栈位置与栈段", ORANGE, ORANGE_LIGHT, 84),
    ]
    y=147
    for offset,title,detail,color,fill,height in items:
        f.text(219,y+height/2,f"+0x{offset:02X}",22,mono=True,anchor="rm")
        f.rect(235,y,914,y+height,fill,color,radius=0)
        f.text(252,y+height/2,title,24,color,bold=True,anchor="lm")
        f.text(892,y+height/2,detail,21,color,anchor="rm")
        y+=height
    f.text(70, 125, "RSP（保存帧起点）", 22, BLUE, bold=True)
    f.arrow([(932,410),(1012,410)],ORANGE,4)
    f.rect(1020, 214, 1370, 507, WHITE, NAVY, radius=0)
    f.text(1039, 232, "interrupt_dispatch()", 22, bold=True,mono=True)
    f.text(1039, 282, "识别中断向量", 22)
    f.text(1039, 330, "处理设备 / 输出异常", 21)
    f.text(1039, 381, "恢复通用寄存器", 22)
    f.text(1039, 429, "IRETQ 返回原程序", 23, TEAL, bold=True)
    f.text(70, 668, "硬件中断与断点正常返回。不可恢复的异常会打印诊断信息并停机。", 23, bold=True)
    f.save("irq-stack-frame.png")


def exception_flow():
    f = Figure(1440, 536, background=WHITE)
    f.text(70, 30, "CPU 发现异常之后怎么办？", 30, bold=True)
    entries = [
        (70, "int3", "#BP · 向量 3", TEAL, TEAL_LIGHT),
        (400, "除以 0", "#DE · 向量 0", ORANGE, ORANGE_LIGHT),
        (730, "ud2", "#UD · 向量 6", ORANGE, ORANGE_LIGHT),
        (1060, "访问未映射页", "#PF · 向量 14", ORANGE, ORANGE_LIGHT),
    ]
    for x,title,detail,color,fill in entries:
        f.rect(x,104,x+310,201,fill,color,radius=0)
        f.center((x,108,x+310,153),title,24,color,True)
        f.center((x,155,x+310,197),detail,22)
        f.arrow([(x+155,205),(x+155,264)],color,3)
    f.rect(70,269,1370,349,PURPLE_LIGHT,PURPLE,radius=0)
    f.center((70,269,1370,349),"CPU 根据向量找到 IDT 入口，跳到异常处理程序",26,PURPLE,True)
    f.arrow([(225,353),(225,406)],TEAL,4)
    f.arrow([(885,353),(885,406)],ORANGE,4)
    f.rect(70,410,530,505,TEAL_LIGHT,TEAL,radius=0)
    f.text(91,427,"断点异常",25,TEAL,bold=True)
    f.text(91,469,"打印信息，IRETQ 返回",22)
    f.rect(608,410,1370,505,ORANGE_LIGHT,ORANGE,radius=0)
    f.text(630,427,"无法恢复的异常",25,ORANGE,bold=True)
    f.text(630,469,"打印向量、RIP、错误码（缺页还显示 CR2），停机",21)
    f.save("irq-exception-flow.png")


if __name__ == "__main__":
    interrupt_flow()
    idt_layout()
    pic_and_timer()
    stack_frame()
    exception_flow()
