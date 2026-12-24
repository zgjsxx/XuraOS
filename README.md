# XuraOS

XuraOS 是一个从零开发的 x86-64 操作系统项目。当前版本 **0.6.1** 已具备基础中断、异常处理、内存管理、任务调度和 Ring 3 用户程序运行能力，可以通过 ISO 启动、安装到硬盘并独立运行。

## 当前功能

- 自研两阶段 BIOS 引导程序，从 ISO 或硬盘加载内核，检测 x86-64 CPU，建立四级结构的初始页表，并进入 64 位长模式（Long Mode）。
- C 语言编写的独立内核，直接访问 VGA 文本屏幕、PS/2 键盘和串口。
- 256 项 64 位 IDT，支持 CPU 异常诊断及断点返回。
- 8259 PIC 中断控制器、约 100 Hz 的 PIT 定时器和 PS/2 键盘 IRQ1。
- BIOS E820 内存地图、4 KiB 物理页分配、四级虚拟页映射及按需分配的内核堆。
- PIT 抢占式时间片轮转、独立任务栈、任务休眠及退出回收，最多 14 个后台任务。
- 独立用户页表、TSS 内核栈切换、8 个系统调用以及用户内存页的申请与释放。
- 自带交互式命令行和 IDE 硬盘 PIO 驱动。
- ISO 内置安装程序，支持首次安装和在已有 XuraOS 的 IDE 磁盘上重装。
- 安装后可以脱离 ISO 独立启动，并通过 `note` 保存和读取跨重启的数据。

更多功能说明、命令示例、安装过程和版本适用范围，请阅读 [XuraOS 功能说明](docs/FEATURES.md)。

从零了解开机过程、传统 BIOS 和 XuraOS 的第一条引导指令，请阅读 [传统 BIOS 入门](docs/BIOS.md)。

了解三种 CPU 工作模式、GDT 和页表如何改变内存寻址，请阅读 [实模式、保护模式与 64 位模式](docs/CPU_MODES.md)。

了解 CPU 如何处理中断、IDT 如何寻址以及定时器和键盘驱动，请阅读 [中断与异常入门](docs/INTERRUPTS.md)。

了解操作系统如何识别、映射、分配和回收内存，请阅读 [内存管理入门](docs/MEMORY.md)。

了解 CPU 如何在多个内核任务之间切换，请阅读 [任务管理与调度入门](docs/TASKS.md)。

了解第一个用户程序如何请求内核打印文字，请阅读 [用户态和系统调用入门](docs/USER.md)。

## 构建

准备 Python 3 和 GNU 工具链（GCC、GNU assembler、GNU linker、objcopy）。使用 x86_64-elf 交叉工具链、Linux 上的 x86-64 GCC 工具链或 Windows 上的 64 位 MinGW-w64 工具链。

```powershell
python build.py
```

如果工具链未加入 PATH，可以指定其目录。例如本机的 CLion 工具链：

```powershell
python build.py --toolchain "D:\software\clion\CLion 2024.1.6\bin\mingw\bin"
```

产物：

- `build/xuraos-0.6.1-x86_64.iso` — 64 位可启动安装镜像。
- `build/xuraos-floppy.img` — 原始引导软盘镜像。

## 在 QEMU 中安装

以下命令适用于装有 QEMU 的 PowerShell 或 Linux 终端。先创建一块新的、空白的 64 MiB 虚拟 IDE 磁盘（请使用一个尚不存在的文件名）。

```powershell
qemu-img create -f raw build/xuraos-disk.img 64M
qemu-system-x86_64 -machine pc -cpu qemu64 -m 32M -drive "file=build/xuraos-disk.img,format=raw,if=ide,index=0" -cdrom build/xuraos-0.6.1-x86_64.iso -boot d
```

进入 XuraOS 命令行后，输入：

```text
install
YES
```

看到 `Installation complete.` 后关闭虚拟机。从已安装的磁盘启动：

```powershell
qemu-system-x86_64 -machine pc -cpu qemu64 -m 32M -drive "file=build/xuraos-disk.img,format=raw,if=ide,index=0" -boot c
```

要通过终端访问串口命令行，可以在上述 QEMU 命令后添加 `-display none -serial stdio -monitor none`。

安装程序使用整盘原始扇区布局，当前只支持 512 字节逻辑扇区的主 IDE 虚拟硬盘。首次安装请使用专门为 XuraOS 创建的空白虚拟磁盘。

## 在已有 XuraOS 硬盘上重装或升级

保留原来的 IDE 硬盘，从新版 ISO 启动。确认屏幕显示 `Live ISO session`，在命令行输入 `install`。安装程序识别已有系统后，会显示硬盘容量和重装提示。

```text
xura> install
XuraOS detected on primary IDE disk, 64 MiB.
Replace sectors 0-64 with this ISO. Keep the note at sector 65.
Type REINSTALL to continue: REINSTALL
Reinstallation complete. Detach the ISO and boot the IDE disk.
```

输入大写 `REINSTALL` 后，安装程序用当前 ISO 中的系统覆盖 LBA 0–64，保留 LBA 65 的 `note` 和其后的扇区。输入其他内容会取消重装。完成后关机并断开光盘，再从原硬盘启动，用 `version` 和 `note` 检查结果。

重装前会校验两个引导阶段。若运行时出现写入错误，安装程序会尝试从内存备份恢复原系统。重装期间请保持虚拟机运行，关机或断电会丢失内存备份。

## 在 VMware Workstation 中安装

创建或配置虚拟机时，选择传统 BIOS 固件，并添加一块新的空白 **IDE 硬盘**。将虚拟设备节点设置为 `IDE 0:0`，挂载 ISO 作为虚拟光盘启动系统。

如果执行 `disk` 或 `install` 时无法找到硬盘，请检查虚拟机的硬盘类型。当前版本的存储驱动支持 IDE，VMware 为许多来宾系统默认配置的 SCSI、SATA 和 NVMe 硬盘需要相应的驱动才能使用。

安装完成后断开虚拟光盘，使 IDE 硬盘成为启动设备，再启动虚拟机。已有 XuraOS 的虚拟机可以沿用原硬盘，开机按 `Esc` 选择光盘启动，再按上面的步骤重装。

## 内置命令

| 命令 | 功能 |
| --- | --- |
| `help` | 显示命令列表 |
| `version` | 显示系统版本 |
| `clear` | 清空 VGA 屏幕 |
| `echo hello` | 输出文本 |
| `disk` | 检测主 IDE 磁盘 |
| `install` | 首次安装或重装已有 XuraOS 的虚拟硬盘 |
| `note hello` | 保存文本到已安装的磁盘 |
| `note` | 读取保存的文本 |
| `irq` | 显示时钟及键盘中断次数 |
| `uptime` | 显示系统启动以来的时间 |
| `memmap` | 显示 BIOS E820 内存地图 |
| `mem` | 查看物理内存及分配统计 |
| `memtest` | 测试物理页、虚拟页和内核堆分配与回收 |
| `tasks` | 查看任务状态、CPU 时间和切换次数 |
| `spawn` | 启动后台演示任务 |
| `tasktest` | 测试抢占、休眠、任务退出与资源回收 |
| `run` | 运行内置 Ring 3 程序 |
| `usertest` | 测试地址隔离、系统调用、用户页和进程回收 |
| `break` | 测试可以正常返回的断点异常 |
| `fault divide` | 测试除零异常，系统输出诊断并停机 |
| `fault ud` | 测试非法指令异常，系统输出诊断并停机 |
| `fault page` | 测试缺页异常，系统输出诊断并停机 |
| `reboot` | 重启系统 |
| `shutdown` | 在 QEMU 中关机 |

## 验证

```powershell
python tests/smoke.py
python tests/interrupts.py
python tests/memory.py --ram 32 128 256 2048 4096 6144
python tests/tasks.py
python tests/user.py
```

自动化验证会创建临时空白虚拟硬盘，检查 ISO 启动、安装、重装、保留备注及硬盘独立启动、数据持久化、关机、非空目标区域保护、定时器与实际虚拟键盘中断、断点返回及异常停机诊断。内存测试覆盖 32 MiB 至 6 GiB，验证实际读写、页表回收以及重复分配和释放。任务测试验证抢占、休眠、寄存器恢复、后台任务与 Shell 并发以及栈回收。用户态测试验证两个用户进程的隔离、系统调用、用户页分配和异常退出后的资源回收。

## 开发方向

目前内核在单核 x86-64 长模式下运行，启动后根据 E820 扩展恒等映射，物理地址管理上限为 64 GiB，内核堆最大为 64 MiB。PS/2 键盘和 PIT 使用中断，串口和 IDE 磁盘继续采用轮询方式。ISO 支持 64 位 CPU 的传统 BIOS 启动，已在 QEMU 和 VMware Workstation 的 IDE 虚拟磁盘环境中验证。当前用户程序由内核加载，独立地址空间中最多可动态申请 16 个 4 KiB 页。下一阶段优先实现文件系统和 ELF 程序加载，随后推进现代设备驱动、网络和图形界面。
