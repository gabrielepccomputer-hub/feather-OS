.section .multiboot,"a"
.align 4
.long 0x1badb002
.long 0x00000007
.long -(0x1badb002 + 0x00000007)
.long 0
.long 1024
.long 768
.long 16

.section .text
.code32
.global multiboot_entry
.type multiboot_entry, @function
.extern debug_kernel_main
multiboot_entry:
    cli
    mov $debug_stack_top, %esp
    sub $8, %esp
    push %ebx
    push %eax
    call debug_kernel_main

1:
    cli
    hlt
    jmp 1b
.size multiboot_entry, .-multiboot_entry

.section .bss
.align 16
debug_stack_bottom:
    .skip 16384
debug_stack_top:

.section .note.GNU-stack,"",@progbits
