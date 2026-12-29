.section .rodata
.global hello_elf, hello_elf_end, pid_elf, pid_elf_end
 .global c_hello_elf, c_hello_elf_end, c_file_elf, c_file_elf_end
 .global c_message_txt, c_message_txt_end, c_large_elf, c_large_elf_end
 .global user_shell_elf, user_shell_elf_end
 .global c_args_elf, c_args_elf_end, c_exec_args_elf, c_exec_args_elf_end
 .global c_pipe_producer_elf, c_pipe_producer_elf_end, c_pipe_consumer_elf, c_pipe_consumer_elf_end
hello_elf:
    .incbin "hello.elf"
hello_elf_end:
pid_elf:
    .incbin "pid.elf"
pid_elf_end:
.global parent_elf, parent_elf_end
parent_elf:
    .incbin "parent.elf"
parent_elf_end:
c_hello_elf:
    .incbin "c_hello.elf"
c_hello_elf_end:
c_file_elf:
    .incbin "c_file.elf"
c_file_elf_end:
c_message_txt:
    .incbin "../apps/c_message.txt"
c_message_txt_end:
c_large_elf:
    .incbin "c_large.elf"
c_large_elf_end:
user_shell_elf:
    .incbin "user_shell.elf"
user_shell_elf_end:
c_args_elf:
    .incbin "c_args.elf"
c_args_elf_end:
c_exec_args_elf:
    .incbin "c_exec_args.elf"
c_exec_args_elf_end:
c_pipe_producer_elf:
    .incbin "c_pipe_producer.elf"
c_pipe_producer_elf_end:
c_pipe_consumer_elf:
    .incbin "c_pipe_consumer.elf"
c_pipe_consumer_elf_end:

.global c_hold_elf, c_hold_elf_end
c_hold_elf:
    .incbin "c_hold.elf"
c_hold_elf_end:
