#ifndef PANIC_H
#define PANIC_H

#include <stdint.h>

struct kernel_panic_info {
    int limine_revision_ok;
    int bss_zero;
    int framebuffer_available;
    int memory_map_available;
};

__attribute__((noreturn))
void kernel_panic(const char* reason);

void kernel_panic_get_info(struct kernel_panic_info* info);
void kernel_panic_serial_write(const char* text);
void kernel_panic_screen_clear(uint8_t red, uint8_t green, uint8_t blue);
void kernel_panic_screen_fill(uint64_t x, uint64_t y, uint64_t width,
                              uint64_t height, uint8_t red, uint8_t green,
                              uint8_t blue);
void kernel_panic_screen_text(uint64_t x, uint64_t y, const char* text,
                              uint8_t red, uint8_t green, uint8_t blue);

#endif
