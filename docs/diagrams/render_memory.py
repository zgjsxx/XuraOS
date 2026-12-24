"""Render introductory memory-management figures for XuraOS."""

from render_bios import (
    Figure, WHITE, BG, NAVY, MUTED, LINE,
    BLUE, BLUE_LIGHT, TEAL, TEAL_LIGHT, ORANGE, ORANGE_LIGHT,
    PURPLE, PURPLE_LIGHT,
)


def e820_map():
    f = Figure(1440, 640, background=WHITE)
    f.text(70, 30, "还在实模式时，先向 BIOS 询问内存布局", 31, bold=True)
    f.rect(70, 104, 535, 273, BLUE_LIGHT, BLUE, radius=0)
    f.text(93, 121, "INT 15h / E820h", 27, BLUE, bold=True, mono=True)
    f.text(93, 174, "一次返回一个内存区域", 24)
    f.text(93, 221, "EBX 非零表示还有下一项", 22, MUTED)
    f.arrow([(540, 186), (684, 186)], BLUE, 4)
    f.rect(696,105,1370,305,WHITE,NAVY,radius=0)
    f.segment(696,105,1370,157,PURPLE_LIGHT,PURPLE)
    f.center((696,105,1370,157),"0x5000 · 数量、完成标志、保留 (16 B)",23,PURPLE,True)
    for y, address, detail, color in [
        (157,"0x5010","记录 0",TEAL), (206,"0x5028","记录 1",TEAL),
        (255,"0x5040","后续记录 …",MUTED),
    ]:
        f.segment(696,y,1370,y+49,TEAL_LIGHT if color==TEAL else BG,LINE)
        f.text(714,y+12,address,22,color,mono=True)
        f.text(1030,y+11,detail,23,color,bold=True)
    f.text(70, 330, "放大一条 E820 记录（24 字节）", 26, bold=True)
    width=1300/24
    for start,end,label,color,fill in [
        (0,8,"物理起点 / 8 B",BLUE,BLUE_LIGHT),
        (8,16,"区域长度 / 8 B",TEAL,TEAL_LIGHT),
        (16,20,"类型 / 4 B",ORANGE,ORANGE_LIGHT),
        (20,24,"属性 / 4 B",PURPLE,PURPLE_LIGHT),
    ]:
        x0=70+start*width;x1=70+end*width
        f.rect(x0,401,x1,475,fill,color,radius=0)
        f.center((x0,401,x1,475),label,22,color,True)
        f.text(x0,378,f"{start}",20,MUTED,mono=True)
    f.text(1370,378,"24",20,MUTED,mono=True,anchor="rt")
    f.rect(70,516,1370,600,WHITE,LINE,radius=0)
    f.text(90,532,"例如",22,bold=True)
    f.text(240,532,"base = 0x100000",23,BLUE,mono=True,bold=True)
    f.text(625,532,"length = 0x1EE0000",23,TEAL,mono=True,bold=True)
    f.text(1090,532,"type = 1",23,ORANGE,mono=True,bold=True)
    f.text(90,569,"这个类型为 1 的区域是 BIOS 报告的可用 RAM，内核据此判断哪些地址能分配。",23)
    f.save("memory-e820-record.png")


def physical_layout():
    f=Figure(1440,635,background=WHITE)
    f.text(70,30,"32 MiB 虚拟机的内存如何被分配？",31,bold=True)
    f.text(70,84,"以下地址来自 XuraOS 的一次 QEMU 实测，末端地址为不包含的边界。",23,MUTED)
    left,right=70,1370
    x=lambda address:left+(right-left)*address/0x2000000
    for start,end,color in [(0,0x200000,BLUE),(0x200000,0x201000,ORANGE),
                            (0x201000,0x1fe0000,TEAL),(0x1fe0000,0x2000000,PURPLE)]:
        if end-start<0x10000:
            f.line([(x(start),151),(x(start),213)],color,4)
        else:
            f.segment(x(start),151,x(end),213,color,WHITE)
    f.center((x(0x201000),151,x(0x1fe0000),213),"可分配物理页 · 约 29 MiB 空闲",26,WHITE,True)
    for val in (0,0x200000,0x1fe0000,0x2000000):
        xx=x(val)
        f.line([(xx,215),(xx,232)],MUTED,2)
        if val==0x1fe0000:
            f.text(xx,238,f"0x{val:X}",19,MUTED,mono=True,anchor="rt")
        elif val==0x2000000:
            f.text(xx,268,f"0x{val:X}",19,MUTED,mono=True,anchor="rt")
        else:f.text(xx,238,f"0x{val:X}",19,MUTED,mono=True)
    f.text(70,305,"地址范围和用途（局部展开）",25,bold=True)
    rows=[
        ("0x000000–0x1FFFFF","低 2 MiB：BIOS、内核、栈、页表等",BLUE,BLUE_LIGHT),
        ("0x200000–0x200FFF","两个位图的存储空间（这一例中共 1 页）",ORANGE,ORANGE_LIGHT),
        ("0x201000–0x1FDFFFF","7647 个空闲 4 KiB 物理页",TEAL,TEAL_LIGHT),
        ("0x1FE0000–0x1FFFFFF","BIOS 保留内存",PURPLE,PURPLE_LIGHT),
    ]
    for i,(addr,detail,color,fill) in enumerate(rows):
        y=355+i*59
        f.rect(70,y,1370,y+51,fill,color,radius=0)
        f.text(85,y+12,addr,22,color,mono=True,bold=True)
        f.text(515,y+11,detail,23,color,bold=True)
    f.save("memory-physical-layout.png")


def bitmap():
    f=Figure(1440,640,background=WHITE)
    f.text(70,30,"PMM 用两个位图管理 4 KiB 物理页",31,bold=True)
    f.text(70,82,"页编号 × 4096 = 物理地址，同一个编号在两张位图中都有一个对应的 Bit。",23,MUTED)
    left,step=330,168
    physical=[0x200000,0x201000,0x202000,0x203000,0x204000,0x205000]
    for i,address in enumerate(physical):
        xx=left+i*step
        f.text(xx+step/2,139,str(address//4096),20,MUTED,mono=True,anchor="mm")
        f.rect(xx,165,xx+step-5,229,ORANGE_LIGHT if i==0 else TEAL_LIGHT,
               ORANGE if i==0 else TEAL,radius=0)
        f.center((xx,165,xx+step-5,229),f"0x{address:X}",23,NAVY,True,True)
    f.text(70,198,"物理页",25,bold=True)
    f.text(70,252,"可用位图",25,TEAL,bold=True)
    f.text(70,290,"1 = 允许分配",20,MUTED)
    f.text(70,344,"已分配位图",25,ORANGE,bold=True)
    f.text(70,381,"1 = 已经占用",20,MUTED)
    for i in range(6):
        xx=left+i*step
        for y,value,color,fill in [(250,0 if i==0 else 1,TEAL,TEAL_LIGHT),
                                    (342,1 if i==1 else 0,ORANGE,ORANGE_LIGHT)]:
            f.rect(xx,y,xx+step-5,y+60,fill,color,radius=0)
            f.center((xx,y,xx+step-5,y+60),str(value),28,color,True,True)
    f.arrow([(left+step*1.5,406),(left+step*1.5,456)],ORANGE,4)
    f.rect(70,468,1370,592,WHITE,LINE,radius=0)
    f.text(92,484,"例如分配页 513",26,ORANGE,bold=True)
    f.text(92,531,"0x201000 已分配位由 0 变为 1；释放之后恢复为 0。",24)
    f.text(92,565,"0x200000 存放位图自身，所以它的可用位是 0，永远不会被 PMM 发放。",22,MUTED)
    f.save("memory-pmm-bitmap.png")


def direct_mapping():
    f=Figure(1440,570,background=WHITE)
    f.text(70,30,"从最初的 2 MiB 扩展到更多内存",31,bold=True)
    f.text(70,85,"早期引导只有一张页目录；内核根据 E820 再增加页目录，保留已有低地址映射。",23,MUTED)
    f.rect(70,161,370,270,BLUE_LIGHT,BLUE,radius=0)
    f.center((70,164,370,217),"PML4 · 0x30000",25,BLUE,True,True)
    f.center((70,215,370,269),"第 0 项",22,BLUE)
    f.arrow([(374,215),(461,215)],BLUE,4)
    f.rect(470,161,795,432,PURPLE_LIGHT,PURPLE,radius=0)
    f.text(493,179,"PDPT · 0x31000",23,PURPLE,bold=True,mono=True)
    for i,label in enumerate(("第 0 项","第 1 项","第 2 项","后续项 …")):
        y=227+i*47
        f.rect(491,y,774,y+41,WHITE,PURPLE,radius=0)
        f.center((491,y,774,y+41),label,21,PURPLE,True)
    for i,(address,region) in enumerate([("0x32000","0–1 GiB"),("0x33000","1–2 GiB"),("0x34000","2–3 GiB"),("…","根据需要继续增加")]):
        y=140+i*96
        f.arrow([(797,247+i*47),(874,247+i*47),(874,y+34),(936,y+34)],TEAL,3)
        f.rect(946,y,1370,y+72,TEAL_LIGHT,TEAL,radius=0)
        f.text(963,y+12,address,22,TEAL,bold=True,mono=True)
        f.text(1174,y+12,region,21)
        f.text(963,y+42,"每个页目录最多映射 1 GiB",19,MUTED)
    f.text(70,505,"每个 PDE 指向一个 2 MiB 大页；动态分配的物理页可以直接通过同名地址访问。",22,bold=True)
    f.text(70,541,"本版本物理地址管理上限为 64 GiB，所有页目录最多使用 64 个预留的低地址页。",21,MUTED)
    f.save("memory-direct-map.png")


def dynamic_mapping():
    f=Figure(1440,585,background=WHITE)
    f.text(70,30,"VMM 如何把虚拟地址映射到一个物理页？",31,bold=True)
    f.text(70,84,"示例：把堆虚拟页 0x4000000000 映射到 PMM 分配的一页，假设物理页为 0x201000。",22,MUTED)
    boxes=[("PML4[0]","第一级"),("PDPT[256]","第二级"),("PD[0]","第三级"),("PT[0]","第四级")]
    for i,(label,sub) in enumerate(boxes):
        x=70+i*325
        f.rect(x,147,x+291,261,PURPLE_LIGHT,PURPLE,radius=0)
        f.center((x,150,x+291,205),label,25,PURPLE,True,True)
        f.center((x,204,x+291,258),sub,22)
        if i:f.arrow([(x-31,203),(x-8,203)],PURPLE,4)
    f.arrow([(1190,265),(1190,314)],TEAL,4)
    f.rect(1010,320,1370,410,TEAL_LIGHT,TEAL,radius=0)
    f.text(1190,334,"物理页起点",22,TEAL,anchor="mt")
    f.text(1190,369,"0x201000",28,TEAL,bold=True,mono=True,anchor="mt")
    f.rect(70,318,840,412,BLUE_LIGHT,BLUE,radius=0)
    f.text(90,332,"程序访问虚拟地址",23,BLUE,bold=True)
    f.text(90,373,"0x400000002A",29,BLUE,bold=True,mono=True)
    f.text(520,373,"页内偏移：0x2A",23)
    f.arrow([(845,366),(1003,366)],TEAL,4)
    f.rect(70,455,1370,541,WHITE,LINE,radius=0)
    f.text(91,478,"物理地址 = 0x201000 + 0x2A = 0x20102A",28,TEAL,bold=True)
    f.save("memory-vmm-mapping.png")


def heap():
    f=Figure(1440,650,background=WHITE)
    f.text(70,30,"内核堆如何在一页内分配小块内存？",30,bold=True)
    f.text(70,83,"示例：第一次 kmalloc(32) 分配 32 字节，头部固定占 32 字节。",23,MUTED)
    f.text(70,152,"① VMM 映射一个 4 KiB 虚拟页后，先建立一个空闲块",25,bold=True)
    f.segment(70,201,218,259,PURPLE,PURPLE)
    f.segment(218,201,1370,259,TEAL_LIGHT,TEAL)
    f.center((70,201,218,259),"头部 32 B",21,WHITE,True)
    f.center((218,201,1370,259),"空闲空间 4064 B",25,TEAL,True)
    f.arrow([(720,265),(720,310)],MUTED,3)
    f.text(70,319,"② 分割内存块并返回数据区的地址",25,bold=True)
    for start,end,title,color,fill in [(70,230,"头部",PURPLE,PURPLE_LIGHT),
                                       (230,407,"已分配 32 B",BLUE,BLUE_LIGHT),
                                       (407,576,"新头部",PURPLE,PURPLE_LIGHT),
                                       (576,1370,"剩余空闲 4000 B",TEAL,TEAL_LIGHT)]:
        f.rect(start,367,end,431,fill,color,radius=0)
        f.center((start,367,end,431),title,21,color,True)
    f.text(70,442,"+0x00",20,mono=True)
    f.text(230,442,"+0x20",20,mono=True)
    f.text(407,442,"+0x40",20,mono=True)
    f.text(576,442,"+0x60",20,mono=True)
    f.arrow([(720,470),(720,508)],MUTED,3)
    f.text(70,516,"③ kfree() 将块标为空闲，并与相邻空闲块合并",25,bold=True)
    f.rect(70,565,1370,621,TEAL_LIGHT,TEAL,radius=0)
    f.center((70,565,1370,621),"全部分配释放后，解除这一区域的虚拟页映射，把物理页归还 PMM。",24,TEAL,True)
    f.save("memory-kernel-heap.png")


if __name__ == "__main__":
    e820_map()
    physical_layout()
    bitmap()
    direct_mapping()
    dynamic_mapping()
    heap()
