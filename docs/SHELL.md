# XuraOS 基础 Shell 入门

适用 XuraOS 0.9.0。开机看到 `xura>` 就可以输入命令。Shell 负责读入你敲的文字、找到对应的命令并显示结果。输入 `help` 可以查看命令列表。

## 第一节　切换目录

从已安装的 IDE 硬盘启动，看到 `XuraFS ready` 后，试着创建一个工作目录。

```text
xura> mkdir work
OK
xura> cd work
xura:/work> pwd
/work
```

看提示符的变化。原来的 `xura>` 表示你在根目录，进入 `work` 后就变成了 `xura:/work>`。这时直接输入 `ls`，看到的是 `work` 里的文件。

![从当前目录和根目录寻找文件的两条路径](images/shell-paths.png)

在 `/work` 里，`cat a.txt` 和 `cat ./a.txt` 都会读取当前目录里的文件。用 `cd ..` 回到上一级，输入 `cd` 或 `cd /` 回到根目录。即使在根目录执行 `cd ..`，也会留在根目录。

## 第二节　写入和追加

在 `/work` 里输入以下命令。

```text
xura:/work> echo Hello > a.txt
OK
xura:/work> echo XuraOS >> a.txt
OK
xura:/work> cat a.txt
Hello
XuraOS
```

`>` 会创建文件或覆盖原内容，`>>` 则在末尾追加。每条 `echo` 都会写入一个换行符。如果文字本身有大于号，可以用引号括起来，例如 `echo "1 > 0"`。目前这两种重定向用于 `echo`。

原来的 `write a.txt text` 也能继续使用，它会覆盖文件并保存指定的文字。文件最大为 4 KiB，整条命令最多 255 个 ASCII 字符。

## 第三节　运行程序

```text
xura:/work> cp ../pid.elf ./p
OK
xura:/work> ./p
2
User PID 2 exited with status 0.
```

`cp` 将根目录中的 `pid.elf` 复制到当前目录，文件名为 `p`。执行 `./p` 时，内核会读取这个文件，检查 ELF 头并在 Ring 3 中运行它。这里的 2 是这次运行的进程号。

![在 XuraOS 中编辑文本和运行复制后的 ELF 程序](images/shell-console.png)

直接输入 `run` 默认运行根目录的 `/hello.elf`。指定路径时，`run ./p` 和 `./p` 都能运行同一个程序。程序结束后，Shell 重新显示提示符。

## 第四节　改错和找回上一条命令

试着输入 `echo ab`，先别按回车。按一次左方向键，再输入 `X`，这时回车就会打印 `aXb`。

| 按键 | 作用 |
| --- | --- |
| ↑ / ↓ | 查看上一条或下一条命令 |
| ← / → | 移动光标 |
| Home / End | 移到行首或行尾 |
| Backspace / Delete | 删除光标前或光标处的字符 |
| Ctrl+U | 清空正在编辑的行 |
| Ctrl+C | 取消当前输入，返回提示符 |

输入 `history` 可以查看最近 8 条命令。还没输入完时按 ↑ 查历史，再按 ↓ 回到最新位置，能找回刚才的草稿。历史只保存在内存里，重启后清空。安装确认单独处理，方向键不会填入确认内容。

## 第五节　Shell 在哪里运行？

现在的 Shell 是 Ring 0 内核任务，程序由 Shell 启动后在 Ring 3 执行。Shell 等待前台程序退出后才继续接受下一条命令。当前版本提供交互式命令、路径解析和基本行编辑。管道、脚本、变量和后台命令仍待实现。

ISO 会话也能体验历史记录、行编辑和运行两个只读示例。创建目录、复制和写入文件需要从硬盘启动。

想看代码，可以从 [行编辑与历史记录](../kernel/shell.c)、[路径解析和文件操作](../kernel/fs.c) 及 [命令分派](../kernel/kernel.c) 开始。自动化测试使用串口和虚拟 PS/2 键盘验证这些操作。

```sh
python tests/shell.py
```

配图可以通过 [render_shell.py](diagrams/render_shell.py) 重新生成。
