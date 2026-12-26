.section .rodata
.global hello_elf, hello_elf_end, pid_elf, pid_elf_end
 .global c_hello_elf, c_hello_elf_end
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
