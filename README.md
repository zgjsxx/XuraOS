# XuraOS

XuraOS 是一个从零开发的 x86-64 操作系统项目。当前版本 **0.2.0** 是可启动、可安装和可独立运行的原生 64 位内核原型。

## 当前功能

- 自研两阶段 BIOS 引导程序，从 ISO 或硬盘加载内核，检测 x86-64 CPU，建立四级结构的初始页表，并进入 64 位长模式（Long Mode）。
- C 语言编写的独立内核，直接访问 VGA 文本屏幕、PS/2 键盘和串口。
- 自带交互式命令行和 IDE 硬盘 PIO 驱动。
- ISO 内置安装程序，可将系统写入一块空白的虚拟 IDE 磁盘。
- 安装后可以脱离 ISO 独立启动，并通过 `note` 保存和读取跨重启的数据。

更多功能说明、命令示例、安装过程和版本适用范围，请阅读 [XuraOS 功能说明](docs/FEATURES.md)。

从零了解开机过程、传统 BIOS 和 XuraOS 的第一条引导指令，请阅读 [传统 BIOS 入门](docs/BIOS.md)。

了解三种 CPU 工作模式、GDT 和页表如何改变内存寻址，请阅读 [实模式、保护模式与 64 位模式](docs/CPU_MODES.md)。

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

- `build/xuraos-0.2.0-x86_64.iso` — 64 位可启动安装镜像。
- `build/xuraos-floppy.img` — 原始引导软盘镜像。

## 在 QEMU 中安装

以下命令适用于装有 QEMU 的 PowerShell 或 Linux 终端。先创建一块新的、空白的 64 MiB 虚拟 IDE 磁盘（请使用一个尚不存在的文件名）。

```powershell
qemu-img create -f raw build/xuraos-disk.img 64M
qemu-system-x86_64 -machine pc -cpu qemu64 -m 32M -drive "file=build/xuraos-disk.img,format=raw,if=ide,index=0" -cdrom build/xuraos-0.2.0-x86_64.iso -boot d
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

安装程序使用整盘原始扇区布局，当前只支持 512 字节逻辑扇区的主 IDE 虚拟硬盘。请只使用专门为 XuraOS 创建的空白虚拟磁盘。

## 在 VMware Workstation 中安装

创建或配置虚拟机时，选择传统 BIOS 固件，并添加一块新的空白 **IDE 硬盘**。将虚拟设备节点设置为 `IDE 0:0`，挂载 ISO 作为虚拟光盘启动系统。

如果执行 `disk` 或 `install` 时无法找到硬盘，请检查虚拟机的硬盘类型。当前版本的存储驱动支持 IDE，VMware 为许多来宾系统默认配置的 SCSI、SATA 和 NVMe 硬盘需要相应的驱动才能使用。

安装完成后断开虚拟光盘，使 IDE 磬盘成为启动设备，再启动虚拟机。

## 内置命令

| 命令 | 功能 |
| --- | --- |
| `help` | 显示命令列表 |
| `version` | 显示系统版本 |
| `clear` | 清空 VGA 屏幕 |
| `echo hello` | 输出文本 |
| `disk` | 检测主 IDE 磁盘 |
| `install` | 将系统安装到空白虚拟硬盘 |
| `note hello` | 保存文本到已安装的磁盘 |
| `note` | 读取保存的文本 |
| `reboot` | 重启系统 |
| `shutdown` | 在 QEMU 中关机 |

## 验证

```powershell
python tests/smoke.py
```

自动化验证会创建临时空白虚拟硬盘，依次检查 64 位内核 ISO 启动、安装取消、确认安装、硬盘独立启动、数据持久化、关机和非空目标区域的保护。

## 开发方向

目前内核在单核 x86-64 长模式下运行，初始页表通过 2 MiB 大页映射低地址空间，设备驱动采用轮询方式。ISO 支持 64 位 CPU 的传统 BIOS 启动，已经针对 QEMU PC 与 IDE 磁盘进行验证。完整图形界面、UEFI、网络、用户态进程、通用内存管理、文件系统和软件包管理器会作为后续独立里程碑逐步开发。
