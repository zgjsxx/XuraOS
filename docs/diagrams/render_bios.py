"""Render the BIOS documentation figures. Requires Python 3 and Pillow."""

from pathlib import Path
import math
import os

from PIL import Image, ImageDraw, ImageFont


OUTPUT = Path(__file__).resolve().parents[1] / "images"
OUTPUT.mkdir(exist_ok=True)

NAVY = "#172C46"
MUTED = "#4B6077"
LINE = "#CBD6E2"
BG = "#F3F6FA"
WHITE = "#FFFFFF"
BLUE = "#1265A8"
BLUE_LIGHT = "#DFEFFC"
TEAL = "#087D78"
TEAL_LIGHT = "#D9F2EE"
ORANGE = "#A9570D"
ORANGE_LIGHT = "#FDE9D5"
PURPLE = "#7251A6"
PURPLE_LIGHT = "#EDE4F7"


def locate_font(candidates):
    for candidate in candidates:
        if Path(candidate).is_file():
            return str(candidate)
    raise SystemExit("Install a Chinese font (Microsoft YaHei or Noto Sans CJK).")


windows_fonts = Path(os.environ.get("WINDIR", "C:/Windows")) / "Fonts"
REGULAR = locate_font([
    windows_fonts / "msyh.ttc",
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc",
])
BOLD = locate_font([
    windows_fonts / "msyhbd.ttc",
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc",
    REGULAR,
])
MONO = locate_font([
    windows_fonts / "consola.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
    REGULAR,
])


def font(size, bold=False, mono=False):
    return ImageFont.truetype(MONO if mono else BOLD if bold else REGULAR, size)


class Figure:
    def __init__(self, width, height, title="", subtitle="", background=BG):
        self.image = Image.new("RGB", (width, height), background)
        self.draw = ImageDraw.Draw(self.image)
        self.width = width
        if title:
            self.text(54, 36, title, 37, bold=True)
            self.text(56, 93, subtitle, 21, color=MUTED)
            self.draw.line((56, 135, width - 56, 135), fill=LINE, width=2)

    def text(self, x, y, value, size=24, color=NAVY, bold=False, mono=False, anchor="lt"):
        self.draw.text((x, y), value, font=font(size, bold, mono), fill=color, anchor=anchor)

    def center(self, rect, value, size=24, color=NAVY, bold=False, mono=False):
        x0, y0, x1, y1 = rect
        self.text((x0 + x1) / 2, (y0 + y1) / 2, value,
                  size, color, bold, mono, anchor="mm")

    def rect(self, x0, y0, x1, y1, fill=WHITE, outline=LINE, radius=9, width=2):
        self.draw.rounded_rectangle((x0, y0, x1, y1), radius=radius,
                                    fill=fill, outline=outline, width=width)

    def segment(self, x0, y0, x1, y1, fill, outline=WHITE):
        self.draw.rectangle((x0, y0, x1, y1), fill=fill, outline=outline, width=2)

    def line(self, points, color=LINE, width=3):
        self.draw.line(points, fill=color, width=width)

    def arrow(self, points, color=MUTED, width=3):
        self.line(points, color, width)
        x0, y0 = points[-2]
        x1, y1 = points[-1]
        angle = math.atan2(y1 - y0, x1 - x0)
        wings = [
            (x1 - 14 * math.cos(angle + 0.48), y1 - 14 * math.sin(angle + 0.48)),
            (x1 - 14 * math.cos(angle - 0.48), y1 - 14 * math.sin(angle - 0.48)),
        ]
        self.draw.polygon([(x1, y1), *wings], fill=color)

    def save(self, name):
        self.image.save(OUTPUT / name, optimize=True)

    def card(self, x, y, width, height, headline, detail, fill, accent):
        self.rect(x, y, x + width, y + height, fill, accent)
        self.text(x + 18, y + 17, headline, 24, color=accent, bold=True)
        self.text(x + 18, y + 56, detail, 20)


def boot_flow():
    f = Figure(1440, 560, "从计算机通电到操作系统",
               "传统 BIOS 初始化设备，找到启动程序并将执行权交给它。")
    xs = [65, 400, 735, 1070]
    for i, (title, detail) in enumerate([
        ("通电 / 复位", "CPU 从复位入口执行"),
        ("BIOS 固件", "初始化硬件及 POST 自检"),
        ("寻找启动设备", "硬盘、光盘等"),
        ("加载引导扇区", "写入内存 0x7C00"),
    ]):
        f.card(xs[i], 205, 290, 113, title, detail, BLUE_LIGHT, BLUE)
        if i > 0:
            f.arrow([(xs[i] - 40, 261), (xs[i] - 7, 261)], BLUE)
    f.text(65, 165, "固件阶段", 23, color=BLUE, bold=True)
    f.text(65, 361, "引导程序与操作系统阶段", 23, color=TEAL, bold=True)
    for i, (title, detail) in enumerate([
        ("进入操作系统", "命令行与系统服务"),
        ("执行内核", "初始化驱动"),
        ("加载内核映像", "建立内核运行环境"),
        ("执行引导程序", "接管启动过程"),
    ]):
        f.card(xs[i], 398, 290, 113, title, detail, TEAL_LIGHT, TEAL)
        if i > 0:
            f.arrow([(xs[i], 454), (xs[i] - 33, 454)], TEAL)
    f.arrow([(1215, 318), (1215, 393)], TEAL)
    f.save("bios-boot-flow.png")


def offset_basics():
    f = Figure(1440, 636, "认识字节、偏移量和扇区",
               "把存储设备想成一排连续编号的小格子，每一格可以存放一个字节。",
               background=WHITE)
    f.text(70, 168, "第一步：从 0 开始给字节编号", 25, bold=True)
    cell = 164
    for i in range(8):
        x = 70+i*cell
        f.text(x+cell/2, 220, str(i), 22, color=MUTED, mono=True, anchor="mm")
        f.rect(x, 244, x+cell-6, 313,
               ORANGE_LIGHT if i == 3 else BLUE_LIGHT, ORANGE if i == 3 else BLUE)
        f.center((x, 244, x+cell-6, 313), "1 字节", 23, bold=True)
    f.arrow([(70, 330), (70, 348), (70+cell*3+cell/2, 348), (70+cell*3+cell/2, 316)], ORANGE)
    f.text(70, 364, "偏移 3 表示距离起点 3 个字节，实际是第 4 个字节。", 24, color=ORANGE, bold=True)
    f.text(70, 420, "第二步：把连续的 512 个字节划为一个扇区", 25, bold=True)
    for i in range(3):
        x = 70+i*438
        f.rect(x, 461, x+429, 552, TEAL_LIGHT, TEAL)
        f.text(x+18, 473, f"LBA {i}", 25, TEAL, bold=True, mono=True)
        f.text(x+18, 510, f"偏移 {i*512}–{(i+1)*512-1}", 23)
    f.text(70, 578, "十六进制写法：512 = 0x200，1024 = 0x400，0x 前缀表示十六进制。",
           24, color=MUTED)
    f.save("bios-offset-basics.png")


def install_cycle():
    f = Figure(1440, 690, background=WHITE)
    f.text(66, 30, "第一次从 ISO 启动", 29, BLUE, bold=True)
    first = [
        (65, 337, "ISO 安装光盘", "包含 XuraOS 启动映像"),
        (420, 690, "BIOS", "识别并加载引导扇区"),
        (778, 1116, "内存 0x7C00", "开始执行引导程序"),
    ]
    for x0, x1, title, detail in first:
        f.rect(x0, 92, x1, 194, BLUE_LIGHT, BLUE, radius=5)
        f.center((x0, 100, x1, 144), title, 25, BLUE, True)
        f.center((x0, 143, x1, 183), detail, 20)
    f.arrow([(340, 143), (411, 143)], BLUE, 4)
    f.arrow([(693, 143), (769, 143)], BLUE, 4)
    f.rect(1168, 103, 1370, 183, WHITE, BLUE, radius=5)
    f.text(1269, 116, "运行成功", 21, BLUE, bold=True, anchor="mt")
    f.text(1269, 149, "Live ISO session", 19, BLUE, mono=True, anchor="mt")
    f.arrow([(1119, 143), (1159, 143)], BLUE, 4)
    f.line([(65, 217), (1370, 217)], LINE, 2)
    f.text(66, 242, "在 XuraOS 中安装", 29, TEAL, bold=True)
    f.rect(65, 302, 541, 405, TEAL_LIGHT, TEAL, radius=5)
    f.center((65, 302, 541, 349), "xura> install", 28, TEAL, True, True)
    f.center((65, 348, 541, 404), "输入 YES，确认写入空白磁盘", 21)
    f.arrow([(544, 352), (771, 352)], TEAL, 4)
    f.text(658, 316, "复制系统", 23, TEAL, bold=True, anchor="mt")
    f.rect(780, 300, 1370, 406, WHITE, TEAL, radius=5)
    f.text(800, 310, "虚拟硬盘", 23, TEAL, bold=True)
    f.segment(803, 352, 934, 392, BLUE_LIGHT, TEAL)
    f.segment(934, 352, 1205, 392, TEAL_LIGHT, TEAL)
    f.segment(1205, 352, 1348, 392, ORANGE_LIGHT, TEAL)
    f.center((803, 352, 934, 392), "引导扇区", 19, NAVY, True)
    f.center((934, 352, 1205, 392), "引导程序及内核", 21, NAVY, True)
    f.center((1205, 352, 1348, 392), "备注区", 19, NAVY, True)
    f.line([(65, 435), (1370, 435)], LINE, 2)
    f.text(66, 458, "下次启动：移除 ISO（或让硬盘优先启动）", 29, ORANGE, bold=True)
    last = [
        (65, 337, "已安装的硬盘", "LBA 0 · 512 字节"),
        (420, 690, "BIOS", "读取硬盘首扇区"),
        (778, 1116, "内存 0x7C00", "同样执行引导程序"),
    ]
    for x0, x1, title, detail in last:
        f.rect(x0, 526, x1, 628, ORANGE_LIGHT, ORANGE, radius=5)
        f.center((x0, 535, x1, 574), title, 25, ORANGE, True)
        f.center((x0, 576, x1, 618), detail, 20)
    f.arrow([(340, 576), (411, 576)], ORANGE, 4)
    f.arrow([(693, 576), (769, 576)], ORANGE, 4)
    f.rect(1168, 536, 1370, 616, WHITE, ORANGE, radius=5)
    f.text(1269, 544, "运行成功", 20, ORANGE, bold=True, anchor="mt")
    f.text(1269, 572, "Installed disk", 18, ORANGE, mono=True, anchor="mt")
    f.text(1269, 593, "session", 18, ORANGE, mono=True, anchor="mt")
    f.arrow([(1119, 576), (1159, 576)], ORANGE, 4)
    f.text(66, 655, "同一个 XuraOS，引导程序的来源从安装光盘变成了已安装的硬盘。", 23, bold=True)
    f.save("bios-install-cycle.png")


def iso_to_memory():
    f = Figure(1440, 470, background=WHITE)
    f.text(60, 29, "ISO 安装光盘", 29, bold=True)
    f.text(912, 29, "内存 RAM", 29, bold=True)
    f.rect(65, 93, 580, 416, WHITE, NAVY, radius=0)
    f.segment(65, 93, 580, 151, BG, NAVY)
    f.center((65, 93, 580, 151), "光盘里的引导记录与目录", 24, NAVY, True)
    f.rect(96, 183, 549, 389, WHITE, BLUE, radius=0)
    f.text(322, 195, "仿真软盘映像", 24, BLUE, bold=True, anchor="mt")
    f.segment(114, 238, 531, 307, ORANGE_LIGHT, NAVY)
    f.center((114, 238, 531, 307), "第一个扇区 LBA 0 · 512 B", 25, ORANGE, True)
    f.segment(114, 307, 531, 372, BLUE_LIGHT, NAVY)
    f.center((114, 307, 531, 372), "第二阶段与内核", 23)
    f.arrow([(322, 154), (322, 178)], BLUE, 3)
    f.rect(900, 93, 1356, 416, WHITE, NAVY, radius=0)
    f.segment(900, 93, 1356, 170, BG, NAVY)
    f.segment(900, 170, 1356, 262, ORANGE_LIGHT, NAVY)
    f.segment(900, 262, 1356, 416, BG, NAVY)
    f.text(1128, 183, "第一阶段引导程序", 26, ORANGE, bold=True, anchor="mt")
    f.text(1128, 223, "0x7C00–0x7DFF", 24, ORANGE, mono=True, anchor="mt")
    f.arrow([(534, 272), (727, 272), (727, 216), (891, 216)], ORANGE, 4)
    f.text(726, 179, "BIOS 读取", 25, ORANGE, bold=True, anchor="mt")
    f.text(726, 305, "512 字节", 22, color=ORANGE, anchor="mt")
    f.save("bios-iso-to-memory.png")


def disk_to_memory():
    f = Figure(1440, 525, background=WHITE)
    f.text(350, 28, "硬盘", 31, bold=True, anchor="mt")
    f.text(1000, 28, "内存 RAM", 31, bold=True, anchor="mt")
    f.text(85, 81, "磁盘字节偏移", 21, color=MUTED)
    f.text(732, 81, "物理地址", 21, color=MUTED)
    f.rect(235, 130, 520, 430, WHITE, NAVY, radius=0)
    f.segment(235, 130, 520, 255, ORANGE_LIGHT, NAVY)
    f.segment(235, 255, 520, 430, BG, NAVY)
    f.text(215, 130, "0x000", 22, mono=True, anchor="rm")
    f.text(215, 255, "0x200", 22, mono=True, anchor="rm")
    f.text(377, 165, "LBA 0", 26, ORANGE, bold=True, mono=True, anchor="mt")
    f.text(377, 208, "512 字节", 24, bold=True, anchor="mt")
    f.text(377, 316, "后续扇区", 25, color=MUTED, anchor="mt")
    f.rect(882, 130, 1167, 430, WHITE, NAVY, radius=0)
    f.segment(882, 130, 1167, 190, BG, NAVY)
    f.segment(882, 190, 1167, 315, ORANGE_LIGHT, NAVY)
    f.segment(882, 315, 1167, 430, BG, NAVY)
    f.text(862, 130, "0x00000", 22, mono=True, anchor="rm")
    f.text(862, 190, "0x07C00", 22, ORANGE, bold=True, mono=True, anchor="rm")
    f.text(862, 315, "0x07E00", 22, mono=True, anchor="rm")
    f.text(1024, 225, "引导程序", 25, ORANGE, bold=True, anchor="mt")
    f.text(1024, 269, "512 字节", 24, bold=True, anchor="mt")
    f.arrow([(522, 194), (665, 194), (665, 253), (874, 253)], ORANGE, 4)
    f.text(664, 149, "BIOS 读盘并复制", 24, ORANGE, bold=True, anchor="mt")
    f.rect(1234, 165, 1387, 230, BLUE_LIGHT, BLUE, radius=0)
    f.center((1234, 165, 1387, 230), "CPU", 30, BLUE, True, True)
    f.arrow([(1234, 198), (1175, 198)], BLUE, 4)
    f.text(1310, 247, "从这里执行", 21, BLUE, anchor="mt")
    f.text(720, 474, "磁盘的 0x000  →  内存的 0x7C00，最后一个字节在 0x7DFF",
           26, bold=True, anchor="mt")
    f.save("bios-disk-to-memory.png")


def segment_address():
    f = Figure(1440, 410, background=WHITE)
    f.text(68, 27, "两种写法，指向同一块内存", 30, bold=True)
    for y, seg, offset in [(107, "0x0000", "0x7C00"), (228, "0x07C0", "0x0000")]:
        f.rect(70, y, 290, y+69, BLUE_LIGHT, BLUE, radius=0)
        f.center((70, y, 290, y+69), seg, 27, BLUE, True, True)
        f.text(304, y+21, "× 16", 25, color=MUTED)
        f.text(414, y+21, "+", 29, color=MUTED)
        f.rect(458, y, 678, y+69, TEAL_LIGHT, TEAL, radius=0)
        f.center((458, y, 678, y+69), offset, 27, TEAL, True, True)
        f.arrow([(681, y+34), (845, y+34), (845, 202), (956, 202)], MUTED, 3)
    f.text(180, 77, "段值", 23, color=BLUE, bold=True, anchor="mt")
    f.text(568, 77, "段内偏移", 23, color=TEAL, bold=True, anchor="mt")
    f.rect(968, 155, 1362, 255, ORANGE_LIGHT, ORANGE, radius=0)
    f.text(1165, 167, "同一个物理地址", 23, color=ORANGE, anchor="mt")
    f.text(1165, 208, "0x7C00", 30, ORANGE, bold=True, mono=True, anchor="mt")
    f.text(70, 354, "实模式地址计算 = 段值 × 16 + 段内偏移", 25, bold=True)
    f.save("bios-segment-address.png")


def load_kernel():
    f = Figure(1440, 593, background=WHITE)
    f.text(260, 28, "启动设备里的数据", 29, bold=True, anchor="mt")
    f.text(260, 68, "ISO 仿真软盘或硬盘", 19, MUTED, anchor="mt")
    f.text(750, 28, "先保留一份原始副本", 29, bold=True, anchor="mt")
    f.text(1210, 28, "再复制到执行地址", 29, bold=True, anchor="mt")
    cols = [(132, 376), (627, 871), (1087, 1331)]
    regions = [
        [(127, 198, BLUE_LIGHT, "第一阶段"), (198, 285, PURPLE_LIGHT, "第二阶段"),
         (285, 468, TEAL_LIGHT, "内核和填充")],
        [(127, 198, BLUE_LIGHT, "第一阶段"), (198, 285, PURPLE_LIGHT, "第二阶段"),
         (285, 468, TEAL_LIGHT, "内核和填充")],
        [(198, 285, PURPLE_LIGHT, "第二阶段"), (285, 468, TEAL_LIGHT, "内核和填充")],
    ]
    labels = [
        [(127, "LBA 0"), (198, "LBA 1"), (285, "LBA 3"), (468, "LBA 191")],
        [(127, "0x20000"), (198, "0x20200"), (285, "0x20600"), (468, "0x30000")],
        [(198, "0x10000"), (285, "0x10400"), (468, "0x1FE00")],
    ]
    for (x0, x1), pieces, breaks in zip(cols, regions, labels):
        for start, end, color, item in pieces:
            f.segment(x0, start, x1, end, color, NAVY)
            f.center((x0, start, x1, end), item, 23, bold=True)
        for y, address in breaks:
            f.text(x0-12, y, address, 20, color=NAVY, mono=True, anchor="rm")
    f.arrow([(378, 162), (427, 162)], BLUE, 4)
    f.rect(431, 139, 558, 185, BLUE_LIGHT, BLUE, radius=0)
    f.center((431, 139, 558, 185), "0x7C00", 21, BLUE, True, True)
    f.arrow([(558, 162), (615, 162)], BLUE, 4)
    f.text(496, 91, "先经 BIOS 装载", 20, BLUE, bold=True, anchor="mt")
    f.arrow([(378, 332), (615, 332)], TEAL, 4)
    f.text(495, 303, "BIOS 读取", 22, TEAL, bold=True, anchor="mt")
    f.text(495, 353, "1–64 + 128–190", 20, color=MUTED, mono=True, anchor="mt")
    f.arrow([(873, 246), (1075, 246)], PURPLE, 4)
    f.arrow([(873, 375), (1075, 375)], TEAL, 4)
    f.text(973, 128, "复制 63.5 KiB", 22, PURPLE, bold=True, anchor="mt")
    f.text(973, 161, "后 127 扇区", 19, MUTED, anchor="mt")
    f.text(720, 514, "0x10000 + 第二阶段预留的 1024 字节 = 0x10400（内核入口）",
           25, color=TEAL, bold=True, anchor="mt")
    f.text(720, 554, "磁盘跳过 LBA 65–127，内存里紧密拼接。图中高度为示意。", 20, MUTED, anchor="mt")
    f.save("bios-load-kernel.png")


def mbr_offsets():
    f = Figure(1440, 842, "512 字节引导扇区的偏移布局",
               "每个字节偏移从 0 开始。上图按真实比例，下面放大扇区末尾。")
    x0, x1 = 70, 1370
    scale = (x1 - x0) / 512
    x = lambda offset: x0 + scale * offset
    f.text(70, 158, "标准 MBR · 完整扇区", 24, bold=True)
    for start, end, fill in [(0, 446, BLUE), (446, 510, TEAL), (510, 512, ORANGE)]:
        f.segment(x(start), 225, x(end), 284, fill)
    f.center((x(0), 225, x(446), 284), "引导代码与数据 · 446 B", 24, WHITE, True)
    f.center((x(446), 225, x(510), 284), "分区表 64 B", 21, WHITE, True)
    for offset in (0, 440, 512):
        f.line([(x(offset), 291), (x(offset), 310)], MUTED, 2)
        f.text(x(offset), 318, str(offset), 20, mono=True,
               anchor="rt" if offset == 512 else "lt")
    f.line([(x(440), 287), (x(440), 351), (70, 351), (70, 389)], ORANGE, 2)
    f.line([(x(512), 287), (x(512), 389)], ORANGE, 2)
    f.text(77, 365, "局部放大 · 偏移 440–511", 23, bold=True)
    z = lambda offset: x0 + (offset - 440) / 72 * (x1 - x0)
    f.text(70, 420, "标准 MBR", 22, bold=True)
    for start, end, fill, label in [
        (440, 446, BLUE, "尾部"), (446, 462, TEAL, "分区项 1"),
        (462, 478, TEAL, "分区项 2"), (478, 494, TEAL, "分区项 3"),
        (494, 510, TEAL, "分区项 4"), (510, 512, ORANGE, ""),
    ]:
        f.segment(z(start), 452, z(end), 510, fill)
        if label:
            f.center((z(start), 452, z(end), 510), label, 22, WHITE, True)
    f.text(70, 531, "XuraOS 引导扇区", 22, bold=True)
    for start, end, fill, label in [
        (440, 448, PURPLE, "标识 8 B"),
        (448, 510, BLUE_LIGHT, "填充 62 B"),
        (510, 512, ORANGE, ""),
    ]:
        f.segment(z(start), 563, z(end), 620, fill)
        if label:
            f.center((z(start), 563, z(end), 620), label, 22,
                     WHITE if fill == PURPLE else NAVY, True)
    for offset in (440, 446, 448, 462, 478, 494, 510, 512):
        fy = 630 if offset in (440, 448, 510) else 665
        f.line([(z(offset), 622), (z(offset), fy)], MUTED, 2)
        f.text(z(offset), fy + 4, str(offset), 18, mono=True,
               anchor="rt" if offset == 512 else "mt")
    f.rect(70, 711, 1370, 820, WHITE, LINE)
    f.text(90, 728, "引导签名 · 2 B", 23, color=ORANGE, bold=True)
    f.text(90, 771, "0x7C00 + 0x1FE（510）= 0x7DFE", 23, color=ORANGE, bold=True)
    for i, value in enumerate(("55", "AA")):
        xx = 890 + i*233
        f.text(xx+100, 721, f"偏移 {510+i} / 0x{0x7DFE+i:X}", 18, color=MUTED, anchor="mt")
        f.rect(xx, 750, xx+200, 804, ORANGE_LIGHT, ORANGE)
        f.center((xx, 750, xx+200, 804), value, 28, ORANGE, bold=True, mono=True)
    f.save("bios-mbr-offsets.png")


def chs_addressing():
    f = Figure(1440, 685, "CHS 与 LBA 如何定位同一扇区",
               "以 1.44 MB 软盘映像为例，每个柱面包含 2 条磁道，每个磁道有 18 个扇区。")
    f.rect(63, 166, 446, 567, WHITE, LINE)
    f.text(85, 187, "磁盘与磁道（示意）", 23, bold=True)
    center = (254, 363)
    for r in (140, 105, 70, 35):
        f.draw.ellipse((center[0] - r, center[1] - r, center[0] + r, center[1] + r),
                       fill=BLUE_LIGHT if r in (140, 70) else WHITE, outline=BLUE, width=3)
    sector_points = [
        (center[0] + r * math.cos(math.radians(angle)),
         center[1] + r * math.sin(math.radians(angle)))
        for r, angles in ((140, range(-90, -69)), (105, range(-70, -91, -1)))
        for angle in angles
    ]
    f.draw.polygon(sector_points, fill=ORANGE_LIGHT, outline=ORANGE, width=3)
    f.arrow([(375, 232), (345, 232), (289, 245)], ORANGE)
    f.text(301, 207, "扇区", 20, color=ORANGE, bold=True)
    f.arrow([(90, 462), (155, 462), (170, 439)], BLUE)
    f.text(85, 513, "同一半径的磁道归入同一柱面", 20)
    f.text(490, 171, "按 LBA 顺序展开（每格 512 字节）", 25, bold=True)
    xx, step = 570, 45
    for s in range(1, 19):
        f.text(xx + (s - 1) * step + step / 2, 216, str(s),
               17, color=MUTED, mono=True, anchor="mm")
    f.text(477, 216, "扇区 S", 20, color=MUTED)
    for row in range(4):
        y = 240 + row * 65
        c, h = divmod(row, 2)
        f.text(475, y + 16, f"C{c} H{h}", 20, mono=True)
        for col in range(18):
            lba = row * 18 + col
            fill = ORANGE_LIGHT if lba == 37 else BLUE_LIGHT if c == 0 else TEAL_LIGHT
            color = ORANGE if lba == 37 else NAVY
            rect = (xx + col * step, y, xx + (col + 1) * step - 2, y + 49)
            f.rect(*rect, fill=fill, outline=ORANGE if lba == 37 else LINE, radius=4)
            f.center(rect, str(lba), 19, color, mono=True, bold=lba == 37)
    f.arrow([(637, 419), (637, 426), (559, 426), (559, 497)], ORANGE)
    f.rect(477, 502, 1378, 566, ORANGE_LIGHT, ORANGE)
    f.text(501, 519, "LBA 37  →  C = 1，H = 0，S = 2", 27, color=ORANGE, bold=True)
    f.rect(64, 599, 1378, 660, WHITE, LINE)
    f.text(88, 618, "LBA 从 0 编号；CHS 的扇区从 1 编号。每经过 18 个 LBA 就换一个磁道。",
           23, bold=True)
    f.save("bios-chs-lba.png")


def disk_layout():
    f = Figure(1440, 735, "XuraOS 磁盘上的系统、备注和文件",
               "以 512 字节逻辑扇区为单位，磁盘字节偏移 = LBA × 512。")
    left, right = 70, 1370
    x = lambda lba: left + lba / 66 * (right - left)
    f.text(70, 166, "第一段启动区和备注 · 按扇区数量绘制", 24, bold=True)
    for a, b, color in [(0, 1, BLUE), (1, 3, PURPLE), (3, 65, TEAL), (65, 66, ORANGE)]:
        f.segment(x(a), 218, x(b), 281, color)
    f.center((x(3), 218, x(65), 281), "内核加载区和填充 · 62 个扇区", 26, WHITE, True)
    f.text(70, 296, "0", 19, mono=True)
    f.text(1370, 296, "66", 19, mono=True, anchor="rt")
    panels = [
        ("LBA 0", "第一阶段引导程序", "0x0000–0x01FF", BLUE, BLUE_LIGHT),
        ("LBA 1–2", "第二阶段预留空间", "0x0200–0x05FF", PURPLE, PURPLE_LIGHT),
        ("LBA 3–64", "内核加载区", "0x0600–0x81FF", TEAL, TEAL_LIGHT),
        ("LBA 65", "持久化备注", "0x8200–0x83FF", ORANGE, ORANGE_LIGHT),
    ]
    for i, (label, detail, limits, color, bg) in enumerate(panels):
        xx = 70 + i*330
        f.rect(xx, 346, xx+307, 470, bg, color)
        f.text(xx+17, 362, label, 24, color, bold=True, mono=True)
        f.text(xx+17, 402, detail, 22, color=NAVY, bold=True)
        f.text(xx+17, 438, limits, 21, color=color, mono=True)
    f.rect(70, 500, 1370, 558, WHITE, LINE)
    f.text(91, 517, "内核的磁盘偏移 3 × 512 = 0x0600", 25, color=TEAL, bold=True)
    f.text(750, 517, "备注的磁盘偏移 65 × 512 = 0x8200", 25, color=ORANGE, bold=True)
    f.text(70, 585, "后续区域（按用途展开）", 24, bold=True)
    for i, (label, detail, color, fill) in enumerate([
        ("66–127", "保留旧数据", ORANGE, ORANGE_LIGHT),
        ("128–190", "内核扩展区", TEAL, TEAL_LIGHT),
        ("191–255", "预留", MUTED, BG),
        ("256–497", "XuraFS 文件系统", BLUE, BLUE_LIGHT),
    ]):
        xx = 70 + i * 330
        f.rect(xx, 628, xx+307, 707, fill, color)
        f.center((xx, 628, xx+307, 667), "LBA " + label, 21, color, True, True)
        f.center((xx, 666, xx+307, 707), detail, 21, color, True)
    f.save("bios-disk-layout.png")


def dap_offsets():
    f = Figure(1440, 676, "INT 13h 扩展读取的磁盘地址包（DAP）",
               "下面以 XuraOS 从硬盘读取 LBA 1 到物理地址 0x20200 为例。")
    left, step = 72, 81
    gh = 227
    fields = [(0, 1, BLUE, "长度"), (1, 2, BLUE, "保留"),
              (2, 4, TEAL, "扇区数"), (4, 6, PURPLE, "缓冲区偏移"),
              (6, 8, PURPLE, "缓冲区段值"), (8, 16, ORANGE, "起始 LBA（64 位）")]
    f.text(72, 169, "字节偏移（十六进制）", 22, bold=True)
    for i in range(16):
        f.text(left+i*step+step/2, 207, f"{i:02X}", 20,
               color=MUTED, mono=True, anchor="mm")
    for a, b, color, label in fields:
        r = (left+a*step, gh, left+b*step-2, gh+63)
        f.segment(*r, color)
        f.center(r, label, 21, WHITE, True)
    data = [0x10, 0, 1, 0, 0, 0, 0x20, 0x20, 1, 0, 0, 0, 0, 0, 0, 0]
    for i, value in enumerate(data):
        r = (left+i*step, 310, left+(i+1)*step-2, 367)
        f.rect(*r, WHITE, LINE, radius=4)
        f.center(r, f"{value:02X}", 25, mono=True, bold=True)
    f.card(70, 416, 390, 101, "传输长度", "1 个扇区 = 512 字节", TEAL_LIGHT, TEAL)
    f.card(487, 416, 423, 101, "目标内存", "段:偏移 = 0x2020:0x0000", PURPLE_LIGHT, PURPLE)
    f.card(937, 416, 430, 101, "起始磁盘扇区", "LBA = 1", ORANGE_LIGHT, ORANGE)
    f.arrow([(left+3*step, 368), (left+3*step, 400), (261, 400), (261, 413)], TEAL)
    f.arrow([(left+6*step, 368), (left+6*step, 400), (698, 400), (698, 413)], PURPLE)
    f.arrow([(left+12*step, 368), (left+12*step, 400), (1152, 400), (1152, 413)], ORANGE)
    f.rect(70, 551, 1370, 638, WHITE, LINE)
    f.text(90, 567, "段地址计算", 22, bold=True)
    f.text(90, 605, "0x2020 × 0x10 + 0x0000 = 0x20200", 24, color=PURPLE, mono=True, bold=True)
    f.text(802, 605, "DAP 中的多字节数值按小端序保存。", 20, color=MUTED)
    f.save("bios-dap-offsets.png")


def iso_layout():
    f = Figure(1440, 742, "从 ISO 逻辑块定位 XuraOS 引导映像",
               "光盘每逻辑块 2048 B；软盘仿真映像每扇区 512 B，两种偏移各自独立。")
    start, step = 70, 162
    blocks = [
        (16, "主卷描述符", BLUE_LIGHT, BLUE), (17, "引导记录", ORANGE_LIGHT, ORANGE),
        (18, "终止记录", BLUE_LIGHT, BLUE), (19, "小端路径表", BLUE_LIGHT, BLUE),
        (20, "大端路径表", BLUE_LIGHT, BLUE), (21, "根目录", BLUE_LIGHT, BLUE),
        (22, "引导目录", ORANGE_LIGHT, ORANGE),
        (23, "映像起点", TEAL_LIGHT, TEAL),
    ]
    f.text(70, 165, "ISO 9660 逻辑块（LBA 0–15 的系统区域在左侧省略）", 22, bold=True)
    for index, (lba, label, bg, fg) in enumerate(blocks):
        x = start+index*step
        f.rect(x, 230, x+step-5, 330, bg, fg)
        f.text(x+12, 240, f"LBA {lba}", 22, fg, bold=True, mono=True)
        f.text(x+12, 273, label, 21)
        f.text(x+12, 302, f"0x{lba*2048:04X}", 18, MUTED, mono=True)
    x17 = start+step+77
    x22 = start+6*step+77
    x23 = start+7*step+77
    f.arrow([(x17, 230), (x17, 207), (x22, 207), (x22, 230)], ORANGE)
    f.arrow([(x22, 330), (x22, 372), (x23, 372), (x23, 330)], TEAL)
    f.text(706, 344, "引导目录指向映像起始块 LBA 23", 21, color=TEAL, bold=True)
    f.text(70, 400, "软盘映像内部 · 开头 2048 B（对应 ISO LBA 23）", 25, bold=True)
    widths = [325]*4
    for i, (label, info, bg, fg) in enumerate([
        ("LBA 0", "第一阶段 · 512 B", BLUE_LIGHT, BLUE),
        ("LBA 1", "第二阶段 · 前 512 B", PURPLE_LIGHT, PURPLE),
        ("LBA 2", "第二阶段 · 后 512 B", PURPLE_LIGHT, PURPLE),
        ("LBA 3", "内核起始 · 512 B", TEAL_LIGHT, TEAL),
    ]):
        x = 70 + i*widths[i]
        f.rect(x, 448, x+widths[i]-5, 540, bg, fg)
        f.text(x+16, 460, label, 24, fg, bold=True, mono=True)
        f.text(x+16, 498, info, 22)
        f.text(x, 549, f"+0x{i*512:03X}", 20, color=MUTED, mono=True)
    f.text(1365, 549, "+0x800", 20, color=MUTED, mono=True, anchor="rt")
    f.line([(x23, 373), (x23, 385), (1368, 385), (1368, 448)], TEAL, 2)
    f.rect(70, 598, 1370, 702, WHITE, LINE)
    f.text(92, 615, "计算绝对文件偏移", 24, bold=True)
    f.text(92, 652, "23 × 2048 = 0xB800", 28, color=TEAL, mono=True, bold=True)
    f.text(595, 650, "例如软盘 LBA 3：0xB800 + 3 × 512 = 0xBE00", 23)
    f.save("bios-iso-layout.png")


def long_mode_flow():
    f = Figure(1440, 670, "XuraOS 从 16 位实模式切换至 64 位长模式",
               "从 ISO 或磁盘启动时都经过相同的处理器模式切换路径。")
    steps = [
        (70, "16 位实模式", "boot/boot.s", BLUE_LIGHT, BLUE,
         ["BIOS 装载到 0x7C00", "INT 13h 读取扇区", "加载 GDT", "设置 CR0.PE = 1"]),
        (520, "32 位保护模式", "boot/long_mode.s", PURPLE_LIGHT, PURPLE,
         ["入口 0x10000", "CPUID / A20", "建立初始页表", "设置 PAE、LME、PG"]),
        (970, "64 位长模式", "long_mode.s → entry.s", TEAL_LIGHT, TEAL,
         ["远跳转到 64 位代码段", "入口 0x10400", "清零 BSS 与设置栈", "调用 kernel_main"]),
    ]
    for x, title, file, bg, color, lines in steps:
        f.rect(x, 179, x+400, 501, bg, color)
        f.text(x+24, 203, title, 32, color=color, bold=True)
        f.text(x+24, 258, file, 22, color=color, mono=True)
        f.line([(x+24, 296), (x+376, 296)], color, 2)
        for i, item in enumerate(lines):
            f.text(x+26, 320+i*43, item, 23)
    f.arrow([(470, 332), (511, 332)], PURPLE, 4)
    f.arrow([(920, 332), (961, 332)], TEAL, 4)
    f.rect(70, 540, 1370, 632, WHITE, LINE)
    f.text(96, 559, "最终", 22, color=TEAL, bold=True)
    f.text(96, 593, "GDT → 64 位代码段   •   EFER.LMA = 1   •   CR0.PG = 1   •   xura> 命令提示符",
           26, bold=True)
    f.save("bios-long-mode-flow.png")


def memory_layout():
    f = Figure(1440, 960, "XuraOS 启动阶段的物理内存布局",
               "上方展示前 2 MiB，小区域以细线标识。下方列出精确的半开区间 [起点, 终点)。")
    left, right = 80, 1360
    addr = lambda value: left + value/0x200000*(right-left)
    f.rect(left, 192, right, 250, WHITE, LINE, radius=0)
    ranges = [
        (0x7C00, 0x7E00, BLUE), (0x10000, 0x10400, PURPLE),
        (0x10400, 0x1FE00, TEAL), (0x20000, 0x30000, BLUE),
        (0x30000, 0x33000, ORANGE),
        (0xB8000, 0xB8FA0, BLUE),
    ]
    for start, end, color in ranges:
        f.draw.rectangle((addr(start), 192, max(addr(end), addr(start)+3), 250), fill=color)
    for value in (0, 0x80000, 0x100000, 0x180000, 0x200000):
        xx = addr(value)
        f.line([(xx, 251), (xx, 269)], MUTED, 2)
        f.text(xx, 277, f"0x{value:X}", 20, MUTED, mono=True,
               anchor="lt" if value == 0 else "rt" if value == 0x200000 else "mt")
    f.arrow([(addr(0x90000), 177), (addr(0x90000), 191)], PURPLE)
    f.text(addr(0x90000), 154, "栈初始位置", 19, color=PURPLE, bold=True, anchor="mt")
    f.line([(left, 316), (addr(0x100000), 316)], BLUE, 4)
    f.text(left, 326, "低 1 MiB 区域放大", 22, color=BLUE, bold=True)
    f.line([(addr(0x100000), 316), (right, 316)], LINE, 4)
    f.text(right, 326, "恒等映射范围到 0x1FFFFF", 22, MUTED, anchor="rt")
    f.text(80, 374, "起始地址", 22, bold=True)
    f.text(420, 374, "区域（局部示意，按行排布）", 22, bold=True)
    f.text(1135, 374, "结束地址（不含）", 22, bold=True)
    groups = [
        (0x7C00, 0x7E00, "第一阶段引导扇区", "512 B", BLUE_LIGHT, BLUE),
        (0x10000, 0x10400, "第二阶段引导预留空间", "1 KiB", PURPLE_LIGHT, PURPLE),
        (0x10400, 0x1FE00, "内核加载区（含剩余填充）", "62.5 KiB", TEAL_LIGHT, TEAL),
        (0x20000, 0x30000, "保留的完整启动映像", "128 × 512 B", BLUE_LIGHT, BLUE),
        (0x30000, 0x31000, "PML4", "4 KiB", ORANGE_LIGHT, ORANGE),
        (0x31000, 0x32000, "PDPT", "4 KiB", ORANGE_LIGHT, ORANGE),
        (0x32000, 0x33000, "Page Directory", "4 KiB", ORANGE_LIGHT, ORANGE),
        (0xB8000, 0xB8FA0, "VGA 文本屏幕缓冲", "80 × 25 × 2 B", BLUE_LIGHT, BLUE),
    ]
    for i, (start, end, label, size, bg, fg) in enumerate(groups):
        y = 416+i*51
        f.text(80, y+13, f"0x{start:05X}", 23, mono=True)
        f.rect(367, y, 1095, y+44, bg, fg, radius=6)
        f.text(385, y+10, label, 23, color=fg, bold=True)
        f.text(1077, y+12, size, 20, color=fg, mono=True, anchor="rt")
        f.text(1135, y+13, f"0x{end:05X}", 23, mono=True)
        f.arrow([(258, y+21), (353, y+21)], fg, 2)
    f.rect(80, 843, 1360, 923, WHITE, LINE)
    f.text(100, 859, "内核入口计算", 22, bold=True)
    f.text(100, 893, "0x10000 + 0x400（第二阶段 1 KiB）= 0x10400", 24, color=TEAL, bold=True)
    f.text(1350, 893, "栈 0x90000 向低地址增长", 21, color=MUTED, anchor="rt")
    f.save("bios-memory-layout.png")


def paging():
    f = Figure(1440, 525, "初始页表如何实现 2 MiB 恒等映射",
               "只使用第 0 项建立映射。地址转换过程中，低 2 MiB 的虚拟地址与物理地址相同。")
    for i, (title, value, entry, color, bg) in enumerate([
        ("CR3", "0x30000", "PML4 基址", BLUE, BLUE_LIGHT),
        ("PML4[0]", "0x31003", "指向 0x31000", ORANGE, ORANGE_LIGHT),
        ("PDPT[0]", "0x32003", "指向 0x32000", ORANGE, ORANGE_LIGHT),
        ("PD[0]", "0x00083", "2 MiB 大页", TEAL, TEAL_LIGHT),
    ]):
        x = 70 + i*335
        f.rect(x, 181, x+296, 340, bg, color)
        f.text(x+20, 201, title, 25, color, bold=True, mono=True)
        f.text(x+20, 246, value, 31, color, bold=True, mono=True)
        f.text(x+20, 293, entry, 22)
        if i > 0:
            f.arrow([(x-39, 260), (x-7, 260)], color, 4)
    f.rect(70, 385, 1370, 483, WHITE, LINE)
    f.text(92, 401, "虚拟地址 0x10400", 23, color=TEAL, bold=True)
    f.arrow([(415, 431), (605, 431)], TEAL, 4)
    f.text(630, 401, "物理地址 0x10400", 23, color=TEAL, bold=True)
    f.text(92, 448, "PD[0] 的 PS = 1，页大小为 2 MiB，有效偏移范围 0x000000–0x1FFFFF。", 21)
    f.save("bios-paging.png")


if __name__ == "__main__":
    boot_flow()
    offset_basics()
    install_cycle()
    iso_to_memory()
    disk_to_memory()
    segment_address()
    load_kernel()
    mbr_offsets()
    disk_layout()
    chs_addressing()
    dap_offsets()
    iso_layout()
    long_mode_flow()
    memory_layout()
    paging()
    print(f"Rendered BIOS diagrams in {OUTPUT}")
