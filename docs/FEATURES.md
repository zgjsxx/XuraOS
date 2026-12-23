# XuraOS 功能说明

适用版本 v0.2.0（x86-64）

## 1. 项目简介

XuraOS 是一个从零开发的 64 位操作系统项目，使用 C 语言和 x86 汇编实现引导程序、内核和基础设备驱动。目前已经具备独立启动、交互式操作、硬盘安装以及简单数据持久化的能力，可在 QEMU 虚拟机中运行。

项目的长期目标是逐步建设具备多任务、文件系统、网络和应用程序运行环境的通用操作系统。

## 2. 系统功能

| 模块 | 当前能力 |
| --- | --- |
| 系统引导 | 自研两阶段引导程序，支持从 ISO 光盘镜像和已安装的硬盘启动 |
| 64 位内核 | 支持 x86-64 CPU，进入 64 位长模式（Long Mode）后运行内核代码 |
| 内存分页 | 建立初始页表，使用 2 MiB 大页映射低地址空间 |
| 显示 | 80 × 25 字符的 VGA 文本控制台，支持光标、清屏和滚动 |
| 输入 | 支持 PS/2 键盘和 COM1 串口输入 |
| 命令行 | 内置交互式 Shell，支持系统查询、文本输出、安装和电源控制等命令 |
| 存储驱动 | 支持主 IDE 硬盘的识别、扇区读取和写入 |
| 系统安装 | 通过 ISO 内置的安装命令写入空白虚拟硬盘 |
| 数据持久化 | 支持保存和读取一条文本备注，关机或重启后仍可读取 |
| 电源控制 | 提供重启命令和适用于 QEMU 的关机命令 |

### 2.1 系统启动

启动时，引导程序会从启动设备读取系统映像并进入保护模式。第二阶段引导程序检测 CPU 的 64 位长模式能力，建立初始页表，随后将控制权交给 x86-64 内核。

传统 BIOS 的基础知识和具体实现过程见 [传统 BIOS 入门](BIOS.md)。

成功启动后，系统显示版本、启动方式和命令行提示符。

```text
XuraOS 0.2.0 | x86-64
Live ISO session
Type 'help' for commands.

xura>
```

通过硬盘启动时，启动方式显示为 `Installed disk session`。

### 2.2 控制台与输入

可以使用虚拟机窗口中的键盘输入命令，也可以通过串口在宿主机终端中交互。

键盘支持常见的英文字母、数字、标点、Shift、Caps Lock、退格键和回车键。命令行每次可接收最多 255 个可打印 ASCII 字符，命令名称区分大小写。

### 2.3 系统安装与存储

安装程序支持将当前 ISO 中的 XuraOS 安装到主 IDE 虚拟硬盘。确认安装前会检查磁盘和目标扇区，用户需要输入 `YES` 才会开始写入。

当前版本使用固定扇区布局。

| 逻辑扇区（LBA） | 用途 |
| --- | --- |
| 0 | BIOS 引导扇区 |
| 1–64 | 第二阶段引导程序及内核 |
| 65 | 持久化文本备注 |

安装完成后可以移除 ISO，通过虚拟硬盘独立运行系统。

## 3. 命令使用说明

| 命令 | 示例 | 功能 |
| --- | --- | --- |
| `help` | `help` | 查看所有内置命令 |
| `version` | `version` | 显示当前版本和处理器运行模式 |
| `clear` | `clear` | 清空 VGA 控制台 |
| `echo <text>` | `echo Hello XuraOS` | 输出指定文本 |
| `disk` | `disk` | 检测主 IDE 硬盘并显示其容量 |
| `install` | `install` | 在 ISO 启动会话中安装系统 |
| `note <text>` | `note Hello XuraOS` | 向已安装的硬盘保存一条文本备注 |
| `note` | `note` | 读取已保存的备注 |
| `reboot` | `reboot` | 尝试重启计算机 |
| `shutdown` | `shutdown` | 在支持的 QEMU PC 中关机 |

### 查看系统版本

```text
xura> version
XuraOS 0.2.0 (x86-64 long mode)
```

### 输出文本

```text
xura> echo Hello XuraOS
Hello XuraOS
```

### 检测磁盘

以 64 MiB 虚拟硬盘为例。

```text
xura> disk
Primary IDE disk: 64 MiB
```

### 保存和读取数据

通过已安装的硬盘启动系统后，输入以下命令。

```text
xura> note Welcome to XuraOS
Note saved.
xura> note
Welcome to XuraOS
```

重新启动系统后再次运行 `note`，仍可读取之前保存的内容。每次执行 `note <text>` 会覆盖上一条备注。通过当前 Shell 可以保存最多 250 个 ASCII 字符。

## 4. 如何体验 XuraOS

### 运行要求

- 在支持 x86-64 虚拟 CPU 的环境中运行。
- 推荐使用 QEMU 的 PC 虚拟机，采用传统 BIOS 引导。
- 已验证的虚拟机内存配置为 32 MiB。
- 安装时使用一块 512 字节逻辑扇区的空白主 IDE 虚拟硬盘，示例大小为 64 MiB。

在 VMware Workstation 中，硬盘应使用 `IDE 0:0` 虚拟设备节点。若 VMware 默认创建了 SCSI 硬盘，XuraOS 当前的 IDE 驱动将无法检测到它。请参照 [VMware 安装说明](../README.md#在-vmware-workstation-中安装) 配置空白 IDE 硬盘。

从项目根目录运行以下命令。若尚未生成 ISO，先按照 [README 中的构建说明](../README.md#构建) 执行 `python build.py`。

### 直接从 ISO 启动

```sh
qemu-system-x86_64 -machine pc -cpu qemu64 -m 32M -cdrom build/xuraos-0.2.0-x86_64.iso -boot d
```

启动后输入 `help` 即可体验交互式命令行。

### 安装到虚拟硬盘

创建一块专门用于 XuraOS 的新虚拟磁盘，再从 ISO 启动。

```sh
qemu-img create -f raw build/xuraos-disk.img 64M
qemu-system-x86_64 -machine pc -cpu qemu64 -m 32M -drive "file=build/xuraos-disk.img,format=raw,if=ide,index=0" -cdrom build/xuraos-0.2.0-x86_64.iso -boot d
```

在 XuraOS 中输入以下两行。

```text
xura> install
YES
```

系统显示 `Installation complete.` 后，关闭虚拟机。使用以下命令从虚拟硬盘启动。

```sh
qemu-system-x86_64 -machine pc -cpu qemu64 -m 32M -drive "file=build/xuraos-disk.img,format=raw,if=ide,index=0" -boot c
```

如需使用终端中的串口控制台，可在 QEMU 命令末尾添加 `-display none -serial stdio -monitor none`。

## 5. 功能验证

项目提供 QEMU 自动化测试。

```sh
python tests/smoke.py
```

测试会检查以下功能。

- 64 位 ISO 正常启动和内置命令执行。
- 安装确认与取消。
- 从安装完成的虚拟硬盘独立启动。
- 文本备注在重启虚拟机后仍可读取。
- 目标安装区域存在已有数据时拒绝安装。
- 在 QEMU 中正常关机。

0.2.0 版本的上述自动化测试均已通过。

## 6. 当前版本的适用范围与后续方向

XuraOS 0.2.0 处于基础内核开发阶段。目前以单核、传统 BIOS、VGA 文本控制台和 IDE 虚拟磁盘为运行环境。设备驱动采用轮询方式，内置命令直接由内核处理。

| 后续开发方向 | 计划能力 |
| --- | --- |
| 内存管理 | 物理内存分配、虚拟地址管理及内核堆 |
| 中断和设备驱动 | 中断控制、定时器、扩展硬件驱动 |
| 进程与用户空间 | 进程调度、多任务、系统调用 |
| 文件系统 | 文件、目录、持久化存储管理 |
| 网络 | 网卡驱动、TCP/IP 协议和网络应用 |
| 现代硬件支持 | UEFI、USB、SATA/AHCI、NVMe |
| 系统服务 | 用户账户、权限管理和软件包管理 |
| 图形界面 | 图形显示、窗口管理和桌面应用 |

这些方向属于未来里程碑，当前版本适合用于操作系统开发、引导和底层硬件交互的学习与验证。
