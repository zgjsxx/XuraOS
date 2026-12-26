# 从零理解进程管理

适用 XuraOS 0.9.0。输入 `run parent.elf` 可以运行一个父进程。它会启动 `hello.elf` 和 `pid.elf`，等待两个子进程结束，再输出自己的结果。

```text
xura> run parent.elf
Hello from Ring 3!
4
Both children exited successfully.
User PID 2 exited with status 0.
```

## 第一节　任务和进程有什么区别？

之前的任务表记录了调度所需的栈、寄存器和状态。现在每个用户任务还带有进程信息。

| 信息 | 用途 |
| --- | --- |
| PID | 唯一进程编号 |
| Parent PID | 找到负责等待它的父进程 |
| CR3 | 进程自己的用户页表 |
| Kernel stack | 进入内核时使用的栈 |
| Exit result | 正常退出码或异常向量、错误码和 CR2 |
| State | READY、RUNNING、BLOCKED、EXITED 或 ZOMBIE |

内核任务仍然使用同一套调度器。进程是任务加上地址空间、父子关系和退出记录。

## 第二节　父进程怎样启动子进程？

用户程序通过 `SYS_SPAWN` 把文件路径地址和长度传给内核。内核检查整个用户字符串，读取 XuraFS 文件，验证 ELF64 头部和程序段，然后为子进程分配内核栈、页表和用户页。

子进程使用全新的 CR3。父进程继续运行时，两个地址空间互不影响。

```text
父进程 PID 2
├── 子进程 PID 3，hello.elf
└── 子进程 PID 4，pid.elf
```

如果路径指针越过用户页、长度过大、文件不是有效 ELF，`SYS_SPAWN` 返回 `-1`。创建失败时已经申请的栈和页表都会释放。

## 第三节　wait 为什么不能一直轮询？

如果父进程每次只检查一次子进程状态，它就会不断执行循环，浪费时间片。XuraOS 使用 `BLOCKED` 状态。

1. 父进程调用 `SYS_WAIT`。
2. 内核检查指定 PID 是否是它的子进程。
3. 如果子进程还没结束，父进程记录 `waiting_for` 并进入 BLOCKED。
4. 调度器选择其他 READY 任务。
5. 子进程退出时，内核找到等待它的父进程，将父进程改成 READY。
6. 父进程恢复后，取得退出记录。

检查子进程和进入 BLOCKED 在同一个关中断区域内完成。这样子进程不会在检查之后、阻塞之前退出，避免丢失唤醒事件。

## 第四节　退出结果保存在哪里？

子进程正常调用 `SYS_EXIT` 时，状态放入退出记录。用户态异常则记录异常向量、错误码和 CR2。比如用户程序写入内核代码页，父进程可以看到向量 14、错误码 5 和发生异常的地址。

子进程退出后，调度器会在其他任务的内核栈上释放它的用户页表和内核栈，然后保留一个很小的 ZOMBIE 记录。父进程成功调用 `wait` 后，ZOMBIE 记录才会被删除。

父进程先退出时，子进程变成孤儿。内核清除它的 Parent PID，等它退出后直接回收。

## 第五节　自己测试

```text
xura> run parent.elf
xura> proctest
Spawn, wait and pointer checks: PASS
Orphan cleanup: PASS
Process capacity and fault status: PASS
Process resource reclamation: PASS
Process self-test passed.
```

`proctest` 覆盖父进程等待、非法指针、用户态异常、孤儿回收和任务槽位复用。执行前后输入 `mem`，空闲物理页数量应该相同。

```sh
python tests/processes.py
```

下一步是将文件和终端操作统一成用户态文件描述符，让 Shell 和其他程序使用同一套 `open`、`read`、`write`、`close` 接口。
