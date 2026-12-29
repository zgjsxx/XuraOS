#ifndef XURA_USER_ABI_H
#define XURA_USER_ABI_H

#define USER_CALL_VECTOR 0x81
#define USER_CS 0x1b
#define USER_SS 0x23
#define USER_BASE 0x8000000000
#define USER_HEAP_PAGES 16

#define SYS_WRITE 1
#define SYS_GETPID 2
#define SYS_YIELD 3
#define SYS_SLEEP 4
#define SYS_EXIT 5
#define SYS_ALLOC_PAGE 6
#define SYS_FREE_PAGE 7
#define SYS_TICKS 8
#define SYS_SPAWN 9
#define SYS_WAIT 10
#define SYS_OPEN 11
#define SYS_READ 12
#define SYS_FD_WRITE 13
#define SYS_CLOSE 14
#define SYS_SEEK 15
#define SYS_KEY 16
#define SYS_COMMAND 17
#define SYS_EXEC 20
#define SYS_FORK 21
#define SYS_EXECVE 22
#define SYS_PIPE 23
#define SYS_DUP2 24
#define SYS_WAIT_POLL 25
#define SYS_WAIT_FOREGROUND 26
#define FOREGROUND_FAILED 1
#define FOREGROUND_FAULT 2
#define FOREGROUND_INTERRUPTED 4
#define WAIT_NO_FAULT 0xffffffffffffffff
#define SPAWN_PATH_MAX 255

#define USER_ELF 0
#define USER_ISOLATION 1
#define USER_POINTERS 2
#define USER_READ_PROBE 3
#define USER_WRITE_PROBE 4
#define USER_CLI 5
#define USER_KERNEL_GATE 6
#define USER_PAGES 7
#define USER_EXECUTE_PROBE 8
#define USER_PROCESS_PROBE 9

#endif
