# 用户态 Shell

XuraOS 0.12.0 启动后会运行 `shell.elf`。这个程序位于 Ring 3，负责显示提示符、读取键盘字符、编辑当前命令并处理 `help`、`run` 和 `exit`。

键盘中断仍然由内核接收。用户 Shell 通过 `SYS_KEY` 逐个取得字符，通过 `SYS_WRITE` 回显文字。文件系统命令通过 `SYS_COMMAND` 进入内核的 XuraFS 接口，用户程序通过 `spawn` 和 `wait_process` 启动并等待子进程。

这是迁移的第一阶段。当前版本先迁移命令循环和基础命令，历史记录、左右移动、安装和系统诊断命令仍会继续从内核接口补齐。
