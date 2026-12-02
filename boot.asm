MBALIGN     equ 1 << 0
MEMINFO     equ 1 << 1
VIDINFO     equ 1 << 2
FLAGS       equ MBALIGN | MEMINFO | VIDINFO
MAGIC       equ 0x1BADB002
CHECKSUM    equ -(MAGIC + FLAGS)

section .multiboot
align 4
    dd MAGIC
    dd FLAGS
    dd CHECKSUM
    ; Поля адресов Multiboot (0, так как ядро в формате ELF)
    dd 0, 0, 0, 0, 0
    ; Запрос графического режима:
    dd 0        ; 0 = линейный графический режим (LFB)
    dd 1024      ; ширина
    dd 768      ; высота
    dd 32       ; глубина цвета (32 бита)

section .bss
align 16
stack_bottom:
resb 16384
stack_top:

section .text
global _start
extern kernel_main

_start:
    mov esp, stack_top
    push ebx            ; Передаем multiboot_info_t* первым аргументом в kernel_main(mbi)
    call kernel_main
    cli
.hang:
    hlt
    jmp .hang