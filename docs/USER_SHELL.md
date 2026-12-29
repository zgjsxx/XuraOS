# 用户态 Shell

XuraOS 0.12.0 启动后会运行 `shell.elf`。这个程序位于 Ring 3，负责显示提示符、读取键盘字符、编辑当前命令并处理 `help`、`run` 和 `exit`。

键盘中断仍然由内核接收。用户 Shell 通过 `read(0, ...)` 从标准输入文件描述符取得完整按键值，通过 `SYS_WRITE` 回显文字。文件系统命令通过 `SYS_COMMAND` 进入内核的 XuraFS 接口，用户程序通过 `spawn` 和 `wait_process` 启动并等待子进程。

输入命令时按 Ctrl+C，可以清空当前行。执行 `run` 或双进程管道时按 Ctrl+C，内核结束 Shell 正在等待的前台子进程。Shell 回收子进程并显示 `^C`，随后重新显示提示符。

可以运行 `run /c_hold.elf` 体验前台中断。等屏幕显示 `Foreground program running.` 后按 Ctrl+C。PS/2 键盘和串口均支持。当前前台任务范围是 Shell 直接启动的一个程序或一条双进程管道。
