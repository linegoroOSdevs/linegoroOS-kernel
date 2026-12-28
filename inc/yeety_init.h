#ifndef YEETY_INIT_H
#define YEETY_INIT_H

#include <stdint.h>

struct limine_framebuffer;

struct yeety_memmap_entry {
    uint64_t base;
    uint64_t length;
    uint64_t type; // 0 = usable, 1 = reserved, 2 = bootloader/kernel
};

struct yeety_boot_info {
    const struct limine_framebuffer* fb;
    uint64_t limine_rev;
    int bss_counter;
    const struct yeety_memmap_entry* const* memmap_entries;
    uint64_t memmap_count;
    uint64_t kernel_static_bytes; // Optional rough estimate of .text/.rodata/.data/.bss
};

void yeety_init_run(const struct yeety_boot_info* info);
void yeety_framebuffer_putc(char character);
void yeety_framebuffer_clear(void);

#endif