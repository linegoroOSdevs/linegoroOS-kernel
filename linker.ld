OUTPUT_FORMAT(elf64-x86-64)
OUTPUT_ARCH(i386:x86-64)
ENTRY(_start)

PHDRS
{
    limine_requests PT_LOAD;
    text PT_LOAD FLAGS(5);
    rodata PT_LOAD FLAGS(4);
    data PT_LOAD FLAGS(6);
}

SECTIONS
{
    KERNEL_VMA = 0xffffffff80000000;
    KERNEL_LMA = 0x100000;
    . = KERNEL_VMA + KERNEL_LMA;

    .limine_requests_start ALIGN(CONSTANT(MAXPAGESIZE)) :
        AT(ADDR(.limine_requests_start) - KERNEL_VMA) {
        KEEP(*(.limine_requests_start))
    } :limine_requests

    .limine_requests ALIGN(8) :
        AT(ADDR(.limine_requests) - KERNEL_VMA) {
        KEEP(*(.limine_requests))
    } :limine_requests

    .limine_requests_end ALIGN(8) :
        AT(ADDR(.limine_requests_end) - KERNEL_VMA) {
        KEEP(*(.limine_requests_end))
    } :limine_requests

    .text ALIGN(CONSTANT(MAXPAGESIZE)) :
        AT(ADDR(.text) - KERNEL_VMA) {
        *(.text .text.*)
    } :text

    .rodata ALIGN(CONSTANT(MAXPAGESIZE)) :
        AT(ADDR(.rodata) - KERNEL_VMA) {
        *(.rodata .rodata.*)
    } :rodata

    .data ALIGN(CONSTANT(MAXPAGESIZE)) :
        AT(ADDR(.data) - KERNEL_VMA) {
        *(.data .data.*)
    } :data

    .bss ALIGN(CONSTANT(MAXPAGESIZE)) (NOLOAD) :
        AT(ADDR(.bss) - KERNEL_VMA) {
        *(COMMON)
        *(.bss .bss.*)
    } :data

    /DISCARD/ : {
        *(.eh_frame*)
        *(.note*)
        *(.interp)
        *(.dynamic)
        *(.dynsym)
        *(.gnu.hash)
        *(.hash)
    }
}
