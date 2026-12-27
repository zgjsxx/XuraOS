# XuraOS 用户态 C 运行环境

适用 XuraOS 0.12.0。现在可以运行由 GCC 编译的 C 程序，并通过文件描述符读取 XuraFS 文件。

```text
xura> run c_hello.elf
Hello from a GCC-compiled C program!
User PID 2 exited with status 0.
xura> run c_file.elf
Read through an XuraFS file descriptor.
User PID 3 exited with status 0.
```

## 构成

一个最小 C 程序由三部分组成。

| 文件 | 作用 |
| --- | --- |
| `crt0.S` | 作为程序入口调用 `main`，把返回值交给 `SYS_EXIT` |
| `userlib.c` | 封装系统调用，实现控制台输出、`open`、`read`、`close`、`seek`、`memcpy` 和 `memset` |
| `c_hello.c` | 通过 `puts` 输出一行文字的示例程序 |
| `c_file.c` | 打开 `c_message.txt`，读取内容并写入标准输出 |

用户程序使用 `-ffreestanding` 编译，不依赖宿主机的 libc、启动文件或动态链接器。链接脚本把程序放到 `0x8000000000`，构建脚本再将生成的代码包装为 XuraOS 当前支持的静态 ELF64。

## 系统调用封装

`syscall1` 和 `syscall2` 把编号放进 RAX，把参数放进 RDI、RSI，然后执行 `int 0x81`。

```c
int puts(const char *text) {
    usize size = strlen(text);
    return write(text, size) == (long long)size && write("\n", 1) == 1 ? 0 : -1;
}
```

内核仍然检查用户地址和长度。用户程序只能通过系统调用访问控制台，不能直接写 VGA 或 IDE 端口。

## 构建过程

`build.py` 会完成以下步骤。

1. 编译 `crt0.S`、`userlib.c`、`c_hello.c` 和 `c_file.c`。
2. 用 `apps/user.ld` 链接成一个静态 x86-64 程序。
3. 生成 ELF64 头和两个程序段。
4. 将两个 C ELF 程序和 `c_message.txt` 放进 XuraFS 的初始目录。
5. 生成新的 ISO。

```powershell
python build.py
```

从硬盘启动后，`ls` 可以看到两个 C 程序和文本文件。运行 `run c_file.elf`，就能验证用户程序通过 `open`、`read` 和终端文件描述符读取内容。

## 当前限制

这是 XuraOS 自己的用户态 C 环境，使用 XuraOS 系统调用。它不是 Linux libc，也不能直接运行 Debian 编译的动态 ELF。当前文件读取单次最多返回 512 字节，文件系统每个文件最多 4 KiB。
