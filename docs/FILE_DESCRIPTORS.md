# 用户态文件描述符

XuraOS 0.12.0 为每个用户进程准备了独立的文件描述符表。进程创建时，0、1、2 分别保留给标准输入、标准输出和标准错误。当前可以打开 XuraFS 文件，并从 3 开始分配描述符。

```c
int fd = open("/c_message.txt", 0);
char buffer[128];
long long size = read(fd, buffer, sizeof(buffer));
fd_write(1, buffer, size);
close(fd);
```

`open` 保存文件和进程自己的偏移量。`read` 从当前偏移量复制数据，随后推进偏移量。`seek` 可以把偏移量移动到文件中的指定位置。不同进程打开同一个文件时，偏移量互不影响。

在已安装硬盘会话中，`fd_write` 也可以修改普通文件内容。Live ISO 仍然是只读的。单次文件读写最多处理 512 字节。
