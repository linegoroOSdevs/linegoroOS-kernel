// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tino

//fuck boot.asm i use limine and i dont need to write a bootloader for my kernel. so fuck you boot.asm
//and your yee yee ahh ass code syntax
#include <stdint.h>
#include "keybord.h"
#include "panic.h"
#include "yeety_init.h"

#define COM1 0x3F8
#define BOOT_CONSOLE_TOP 368

struct limine_framebuffer {
    void* address;
    uint64_t width;
    uint64_t height;
    uint64_t pitch;
    uint16_t bpp;
    uint8_t memory_model;
    uint8_t red_mask_size;
    uint8_t red_mask_shift;
    uint8_t green_mask_size;
    uint8_t green_mask_shift;
    uint8_t blue_mask_size;
    uint8_t blue_mask_shift;
};

struct limine_framebuffer_response {
    uint64_t revision;
    uint64_t framebuffer_count;
    struct limine_framebuffer** framebuffers;
};

struct limine_framebuffer_request {
    uint64_t id[4];
    uint64_t revision;
    struct limine_framebuffer_response* response;
};

struct limine_memmap_response {
    uint64_t revision;
    uint64_t entry_count;
    const struct yeety_memmap_entry* const* entries;
};

struct limine_memmap_request {
    uint64_t id[4];
    uint64_t revision;
    struct limine_memmap_response* response;
};

struct limine_file {
    uint64_t revision;
    void* address;
    uint64_t size;
};

struct limine_module_response {
    uint64_t revision;
    uint64_t module_count;
    struct limine_file** modules;
};

struct limine_internal_module {
    const char* path;
    const char* string;
    uint64_t flags;
};

struct limine_module_request {
    uint64_t id[4];
    uint64_t revision;
    struct limine_module_response* response;
    uint64_t internal_module_count;
    struct limine_internal_module** internal_modules;
};

__attribute__((used, section(".limine_requests_start"), aligned(8)))
static volatile uint64_t limine_requests_start[] = {
    0xf6b8f4b39de7d1ae, 0xfab91a6940fcb9cf,
    0x785c6ed015d3e316, 0x181e920a7852b9d9
};

// Magic numbers so Limine knows we are actually a kernel and not a toaster
__attribute__((used, section(".limine_requests"), aligned(8)))
static volatile uint64_t limine_base_revision[] = {
    0xf9562b2d5c95a6c8, 0x6a7b384944536bdc, 0
};

__attribute__((used, section(".limine_requests"), aligned(8)))
static volatile struct limine_framebuffer_request limine_framebuffer_request = {
    .id = {
        0xc7b1dd30df4c8b88, 0x0a82e883a194f07b,
        0x9d5827dcd881dd75, 0xa3148604f6fab11b
    },
    .revision = 0,
    .response = 0
};

__attribute__((used, section(".limine_requests"), aligned(8)))
static volatile struct limine_memmap_request limine_memmap_request = {
    .id = {
        0x67cf3d9d378a806f, 0xe304acdfc50c3c62, 0, 0
    },
    .revision = 0,
    .response = 0
};

__attribute__((used, section(".limine_requests"), aligned(8)))
static volatile struct limine_module_request limine_module_request = {
    .id = {
        0xc7b1dd30df4c8b88, 0x0a82e883a194f07b,
        0x3e7e279702be32af, 0xca1c4f3bd1280cee
    },
    .revision = 1,
    .response = 0,
    .internal_module_count = 0,
    .internal_modules = 0
};

static struct limine_framebuffer* console_framebuffer;
static uint64_t console_x;
static uint64_t console_y;

__attribute__((used, section(".limine_requests_end"), aligned(8)))
static volatile uint64_t limine_requests_end[] = {
    0xadc0e0531bb10d03, 0x9572709f31764c62
};

// Supposed to be zero in .bss; if it isn't, blame cosmic rays
static int secret_counter;

static void outb(uint16_t port, uint8_t value) {
    __asm__ volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

static uint8_t inb(uint16_t port) {
    uint8_t value;
    __asm__ volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static void serial_init(void) {
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x80);
    outb(COM1 + 0, 0x03);
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03);
    outb(COM1 + 2, 0xC7);
    outb(COM1 + 4, 0x0B);
}

static void serial_write(const char* text) {
    while (*text != '\0') {
        for (unsigned int retries = 0;
             retries < 100000 && (inb(COM1 + 5) & 0x20) == 0;
             retries++) {
        }
        outb(COM1, (uint8_t)*text++);
    }
}

static int serial_try_read_char(char* character) {
    if ((inb(COM1 + 5) & 0x01) == 0) {
        return 0;
    }

    *character = (char)inb(COM1);
    if (*character == '\r') {
        *character = '\n';
    }
    return 1;
}

static uint32_t color_component(uint8_t value, uint8_t size, uint8_t shift,
                                uint16_t bpp) {
    if (size == 0 || size > 16 || shift + size > bpp) {
        return 0;
    }

    uint64_t maximum = (1ULL << size) - 1;
    return (uint32_t)(((uint64_t)value * maximum / 255) << shift);
}

static uint32_t make_color(const struct limine_framebuffer* framebuffer,
                           uint8_t red, uint8_t green, uint8_t blue) {
    return color_component(red, framebuffer->red_mask_size,
                           framebuffer->red_mask_shift, framebuffer->bpp) |
           color_component(green, framebuffer->green_mask_size,
                           framebuffer->green_mask_shift, framebuffer->bpp) |
           color_component(blue, framebuffer->blue_mask_size,
                           framebuffer->blue_mask_shift, framebuffer->bpp);
}

static void put_pixel(const struct limine_framebuffer* framebuffer,
                      uint64_t x, uint64_t y, uint32_t color) {
    if (x >= framebuffer->width || y >= framebuffer->height) {
        return;
    }

    uint8_t bytes_per_pixel = (uint8_t)(framebuffer->bpp / 8);
    volatile uint8_t* pixel = (volatile uint8_t*)framebuffer->address +
                              y * framebuffer->pitch + x * bytes_per_pixel;
    for (uint8_t byte = 0; byte < bytes_per_pixel; byte++) {
        pixel[byte] = (uint8_t)(color >> (byte * 8));
    }
}

static void fill_rect(const struct limine_framebuffer* framebuffer,
                      uint64_t x, uint64_t y, uint64_t width, uint64_t height,
                      uint32_t color) {
    for (uint64_t row = 0; row < height; row++) {
        for (uint64_t col = 0; col < width; col++) {
            put_pixel(framebuffer, x + col, y + row, color);
        }
    }
}

// Hand-crafted pixel font because printf is out of office
static const char glyph_chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:-.>";
static const uint8_t glyphs[][7] = {
    {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11},
    {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E},
    {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E},
    {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C},
    {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F},
    {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10},
    {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F},
    {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11},
    {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E},
    {0x07, 0x02, 0x02, 0x02, 0x12, 0x12, 0x0C},
    {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11},
    {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F},
    {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11},
    {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11},
    {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E},
    {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10},
    {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D},
    {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11},
    {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E},
    {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04},
    {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E},
    {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04},
    {0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A},
    {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11},
    {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04},
    {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F},
    {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E},
    {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},
    {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F},
    {0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E},
    {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02},
    {0x1F, 0x10, 0x10, 0x1E, 0x01, 0x01, 0x1E},
    {0x0E, 0x10, 0x10, 0x1E, 0x11, 0x11, 0x0E},
    {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},
    {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E},
    {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x01, 0x0E},
    {0x00, 0x04, 0x04, 0x00, 0x04, 0x04, 0x00},
    {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04},
    {0x10, 0x08, 0x04, 0x02, 0x04, 0x08, 0x10}
};

static void draw_text(const struct limine_framebuffer* framebuffer,
                      uint64_t x, uint64_t y, const char* text,
                      uint32_t color) {
    const uint64_t scale = 1;

    while (*text != '\0') {
        char character = *text++;
        if (character >= 'a' && character <= 'z') {
            character = (char)(character - 'a' + 'A');
        }

        if (character != ' ') {
            for (unsigned int glyph = 0;
                 glyph < sizeof(glyph_chars) - 1;
                 glyph++) {
                if (glyph_chars[glyph] != character) {
                    continue;
                }

                for (uint64_t row = 0; row < 7; row++) {
                    for (uint64_t col = 0; col < 5; col++) {
                        if ((glyphs[glyph][row] & (1U << (4 - col))) != 0) {
                            fill_rect(framebuffer, x + col * scale,
                                      y + row * scale, scale, scale, color);
                        }
                    }
                }
                break;
            }
        }

        x += 6 * scale;
    }
}

static uint16_t read_u16(const uint8_t* data) {
    return (uint16_t)(data[0] | ((uint16_t)data[1] << 8));
}

static uint32_t read_u32(const uint8_t* data) {
    return (uint32_t)data[0] |
           ((uint32_t)data[1] << 8) |
           ((uint32_t)data[2] << 16) |
           ((uint32_t)data[3] << 24);
}

static void draw_boot_logo(const struct limine_framebuffer* framebuffer) {
    struct limine_module_response* response = limine_module_request.response;
    if (response == 0 || response->module_count == 0 ||
        response->modules == 0 || response->modules[0] == 0) {
        return;
    } //this logo has a 1 BIG HACK i paint it logo it was 1 pixel white and i dont like it but i lazy tooo fix it
    //pls dont kill me :(

    const uint8_t* bmp = (const uint8_t*)response->modules[0]->address;
    uint64_t size = response->modules[0]->size;
    if (size < 54 || bmp[0] != 'B' || bmp[1] != 'M') {
        return;
    }

    uint32_t pixel_offset = read_u32(bmp + 10);
    uint32_t width = read_u32(bmp + 18);
    int32_t signed_height = (int32_t)read_u32(bmp + 22);
    uint16_t bpp = read_u16(bmp + 28);
    uint32_t row_size = 0;

    if (width == 0 || signed_height == 0) {
        return;
    }

    uint32_t height = signed_height < 0
        ? (uint32_t)(-signed_height)
        : (uint32_t)signed_height;
    if ((bpp != 24 && bpp != 32) || pixel_offset >= size) {
        return;
    }

    uint64_t scale = 1;
    if (width > framebuffer->width / 2 || height > framebuffer->height / 3) {
        scale = 2;
    }
    if (scale > 1 &&
        (width / scale == 0 || height / scale == 0)) {
        scale = 1;
    }

    uint64_t draw_width = width / scale;
    uint64_t draw_height = height / scale;
    uint64_t x_origin = draw_width < framebuffer->width
        ? (framebuffer->width - draw_width) / 2
        : 0;
    uint64_t y_origin = 16;
    uint64_t bytes_per_pixel = bpp / 8;
    row_size = (width * bytes_per_pixel + 3) & ~3U;
    if (pixel_offset + row_size * height > size) {
        return;
    }

    for (uint64_t y = 0; y < draw_height; y++) {
        uint64_t source_y = y * scale;
        uint64_t bmp_row = signed_height < 0
            ? source_y
            : height - 1 - source_y;
        const uint8_t* row = bmp + pixel_offset + bmp_row * row_size;

        for (uint64_t x = 0; x < draw_width; x++) {
            const uint8_t* pixel = row + x * scale * bytes_per_pixel;
            uint32_t color = make_color(framebuffer,
                                        pixel[2], pixel[1], pixel[0]);
            put_pixel(framebuffer, x_origin + x, y_origin + y, color);
        }
    }
}

static void framebuffer_show(const char* status) {
    console_framebuffer = 0;
    struct limine_framebuffer_response* response =
        limine_framebuffer_request.response;
    if (response == 0 || response->framebuffer_count == 0 ||
        response->framebuffers == 0 || response->framebuffers[0] == 0) {
        return;
    }

    struct limine_framebuffer* framebuffer = response->framebuffers[0];
    if (framebuffer->address == 0 || framebuffer->memory_model != 1 ||
        (framebuffer->bpp != 24 && framebuffer->bpp != 32)) {
        return;
    }

    uint64_t bytes_per_pixel = framebuffer->bpp / 8;
    if (framebuffer->pitch < framebuffer->width * bytes_per_pixel) {
        return;
    }

    uint32_t background = make_color(framebuffer, 0, 0, 0);
    uint32_t foreground = make_color(framebuffer, 235, 240, 255);
    uint32_t success = make_color(framebuffer, 100, 240, 160);
    uint32_t failure = make_color(framebuffer, 255, 110, 110);

    fill_rect(framebuffer, 0, 0, framebuffer->width, framebuffer->height,
              background);
    draw_boot_logo(framebuffer);
    console_framebuffer = framebuffer;
    console_x = 48;
    console_y = BOOT_CONSOLE_TOP;
    draw_text(framebuffer, 48, 282, "Limine booted the 64-bit C kernel",
              foreground);
    draw_text(framebuffer, 48, 322,
              "Limine protocol and BSS checks:", foreground);
    draw_text(framebuffer, 48, 346, status,
              status[0] == 'P' ? success : failure);
}

static void framebuffer_console_newline(void) {
    console_x = 48;
    console_y += 12;
    if (console_framebuffer == 0 ||
        console_y + 7 < console_framebuffer->height) {
        return;
    }

    // Scrolling the framebuffer by hand because GPU drivers are a myth right now
    uint64_t bytes_per_pixel = console_framebuffer->bpp / 8;
    uint64_t row_bytes = console_framebuffer->width * bytes_per_pixel;
    volatile uint8_t* address =
        (volatile uint8_t*)console_framebuffer->address;
    for (uint64_t y = BOOT_CONSOLE_TOP;
         y + 12 < console_framebuffer->height; y++) {
        volatile uint8_t* destination =
            address + y * console_framebuffer->pitch;
        volatile uint8_t* source =
            address + (y + 12) * console_framebuffer->pitch;
        for (uint64_t byte = 0; byte < row_bytes; byte++) {
            destination[byte] = source[byte];
        }
    }

    uint32_t background = make_color(console_framebuffer, 0, 0, 0);
    fill_rect(console_framebuffer, 0, console_framebuffer->height - 12,
              console_framebuffer->width, 12, background);
    console_y = console_framebuffer->height - 12;
}

void yeety_framebuffer_putc(char character) {
    if (console_framebuffer == 0 || character == '\r') {
        return;
    }

    if (character == '\n') {
        framebuffer_console_newline();
        return;
    }

    if (character == '\b') {
        if (console_x > 48) {
            console_x -= 6;
            uint32_t background = make_color(console_framebuffer, 0, 0, 0);
            fill_rect(console_framebuffer, console_x, console_y, 6, 7,
                      background);
        }
        return;
    }

    char text[] = {character, '\0'};
    uint32_t foreground = make_color(console_framebuffer, 235, 240, 255);
    draw_text(console_framebuffer, console_x, console_y, text, foreground);
    console_x += 6;

    if (console_x + 6 > console_framebuffer->width) {
        framebuffer_console_newline();
    }
}

void yeety_framebuffer_clear(void) {
    if (console_framebuffer == 0) {
        return;
    }

    uint32_t background = make_color(console_framebuffer, 0, 0, 0);
    uint32_t foreground = make_color(console_framebuffer, 235, 240, 255);
    fill_rect(console_framebuffer, 0, 0, console_framebuffer->width,
              console_framebuffer->height, background);
    console_x = 48;
    console_y = 48;
    draw_text(console_framebuffer, console_x, console_y, "YEETY SHELL",
              foreground);
    console_y += 24;
    console_x = 48;
}
// tui test: Norton Commander 

static void tui_draw_frame(unsigned int pane, unsigned int selected,
                           const char* status) {
    if (console_framebuffer == 0) {
        return; // No framebuffer = no cyan flex today
    }

    // Classic DOS blue + blinding cyan, because eye strain builds character
    uint32_t background    = make_color(console_framebuffer, 0, 64, 138);
    uint32_t panel         = make_color(console_framebuffer, 0, 78, 160);
    uint32_t header_bg     = make_color(console_framebuffer, 0, 210, 210);
    uint32_t border        = make_color(console_framebuffer, 140, 215, 255);
    uint32_t text          = make_color(console_framebuffer, 240, 246, 255);
    uint32_t header_text   = make_color(console_framebuffer, 0, 20, 40);
    uint32_t selected_bg   = make_color(console_framebuffer, 0, 210, 210);
    uint32_t selected_fg   = make_color(console_framebuffer, 0, 20, 40);
    uint32_t yellow        = make_color(console_framebuffer, 255, 220, 80);

    uint64_t width  = console_framebuffer->width;
    uint64_t height = console_framebuffer->height;
    fill_rect(console_framebuffer, 0, 0, width, height, background);

    // Hardcoded 780x480 fortress of solitude
    const uint64_t box_w = 780;
    const uint64_t box_h = 480;
    uint64_t left = width  > box_w + 40 ? (width  - box_w) / 2 : 12;
    uint64_t top  = height > box_h + 40 ? (height - box_h) / 2 : 12;
    if (left + box_w > width)  left = width  > box_w ? width  - box_w : 0;
    if (top  + box_h > height) top  = height > box_h ? height - box_h : 0;

    // Outer frame (2px border, zero drop shadows—living on the flat edge)
    fill_rect(console_framebuffer, left, top, box_w, box_h, panel);
    fill_rect(console_framebuffer, left, top, box_w, 2, border);
    fill_rect(console_framebuffer, left, top + box_h - 2, box_w, 2, border);
    fill_rect(console_framebuffer, left, top, 2, box_h, border);
    fill_rect(console_framebuffer, left + box_w - 2, top, 2, box_h, border);

    // Header bar (claims F10 exits; F10 is currently in witness protection)
    fill_rect(console_framebuffer, left + 2, top + 2, box_w - 4, 24, header_bg);
    draw_text(console_framebuffer, left + 14, top + 10,
              "LINEGORO OS TUI", header_text);
    draw_text(console_framebuffer, left + box_w - 110, top + 10,
              "F10 EXIT", header_text);

    uint64_t pane_y      = top + 36;
    uint64_t pane_height = 330;
    uint64_t pane_width  = 374;
    uint64_t divider_x   = left + 389;
    uint64_t right_x     = left + 398;

    // Pane top rules + center divider
    fill_rect(console_framebuffer, left + 6, pane_y, pane_width, 2, border);
    fill_rect(console_framebuffer, right_x, pane_y, pane_width - 4, 2, border);
    fill_rect(console_framebuffer, divider_x, pane_y, 2, pane_height, border);

    draw_text(console_framebuffer, left + 18, pane_y + 12,
              "NAME", pane == 0 ? yellow : text);
    draw_text(console_framebuffer, left + 220, pane_y + 12,
              "TYPE", pane == 0 ? yellow : text);

    const char* left_items[] = {
        "../", "kernel.elf", "linegoro-os.iso",
        "limine.conf", "readme", "build/"
    };
    const char* left_types[] = {
        "DIR", "ELF", "ISO", "CONF", "TEXT", "DIR"
    };
    for (unsigned int i = 0; i < 6; i++) {
        uint64_t item_y = pane_y + 38 + i * 42;
        uint32_t fg = text;
        if (pane == 0 && i == selected) {
            fill_rect(console_framebuffer, left + 10, item_y - 5,
                      pane_width - 10, 30, selected_bg);
            fg = selected_fg;
        }
        draw_text(console_framebuffer, left + 18, item_y, left_items[i], fg);
        draw_text(console_framebuffer, left + 220, item_y, left_types[i], fg);
    }

    draw_text(console_framebuffer, right_x + 18, pane_y + 12,
              "SYSTEM", pane == 1 ? yellow : text);
    const char* right_items[] = {
        "CPU: X86-64",
        "BOOT: LIMINE",
        "VIDEO: FRAMEBUFFER",
        "INPUT: PS/2",
        "SERIAL: COM1",
        "DISPLAY TEST"
    };
    for (unsigned int i = 0; i < 6; i++) {
        uint64_t item_y = pane_y + 38 + i * 42;
        uint32_t fg = text;
        if (pane == 1 && i == selected) {
            fill_rect(console_framebuffer, right_x + 8, item_y - 5,
                      pane_width - 16, 30, selected_bg);
            fg = selected_fg;
        }
        draw_text(console_framebuffer, right_x + 18, item_y, right_items[i], fg);
    }

    // Status bar
    fill_rect(console_framebuffer, left + 6, top + 378, box_w - 12, 2, border);
    draw_text(console_framebuffer, left + 18, top + 392, "STATUS:", yellow);
    draw_text(console_framebuffer, left + 96, top + 392, status, text);

    // Function-key footer (finally evicted the duplicate 10 EXIT)
    const char* keys[] = {
        "1 HELP", "2 MENU", "3 VIEW", "4 EDIT", "5 COPY", "6 RENAME", "9 SHELL"
    };
    const uint64_t key_offsets[] = { 16, 120, 224, 328, 432, 536, 668 };
    fill_rect(console_framebuffer, left + 6, top + 430, box_w - 12, 40, header_bg);
    for (unsigned int i = 0; i < 7; i++) {
        draw_text(console_framebuffer, left + key_offsets[i], top + 443,
                  keys[i], header_text);
    }

    console_x = left + 32;
    console_y = top + 420;
}

static void tui_run(void) {
    unsigned int pane = 0;
    unsigned int selected = 0;
    const char* status = "TUI READY";

    serial_write("\r\nStarting tuiTEST interface. Press ESC to exit.\r\n");
    tui_draw_frame(pane, selected, status);

    for (;;) {
        char character = 0;
        // Polling serial + PS/2 until the CPU gets dizzy
        if (!serial_try_read_char(&character) &&
            !keybord_try_read_char(&character)) {
            __asm__ volatile("pause");
            continue;
        }

        if (character == 27) {
            serial_write("\r\nReturning to shell.\r\n");
            yeety_framebuffer_clear();
            return;
        }

        if (character == 'w' || character == 'W' || character == (char)0x11) {
            selected = selected == 0 ? 5 : selected - 1;
        } else if (character == 's' || character == 'S' || character == (char)0x12) {
            selected = (selected + 1) % 6;
        } else if (character == '\t') {
            pane = pane == 0 ? 1 : 0;
            selected = 0;
        } else if (character == (char)0x13) {
            pane = 0;
            selected = 0;
        } else if (character == (char)0x14) {
            pane = 1;
            selected = 0;
        } else if (character >= '1' && character <= '6') {
            selected = (unsigned int)(character - '1');
        } else if (character == '\n' || character == '\r') {
            if (pane == 0) {
                const char* left_status[] = {
                    "DIRECTORY: /",
                    "FILE: KERNEL.ELF",
                    "FILE: LINEGORO-OS.ISO",
                    "FILE: LIMINE.CONF",
                    "FILE: README",
                    "DIRECTORY: BUILD"
                };
                status = left_status[selected];
            } else if (selected == 5) {
                if (console_framebuffer != 0) {
                    // Instant 1990s TV color-bar jumpscare with a yellow sticker in the middle
                    uint64_t w = console_framebuffer->width;
                    uint64_t h = console_framebuffer->height;
                    fill_rect(console_framebuffer, 0, 0, w / 3, h,
                              make_color(console_framebuffer, 255, 70, 70));
                    fill_rect(console_framebuffer, w / 3, 0, w / 3, h,
                              make_color(console_framebuffer, 70, 255, 140));
                    fill_rect(console_framebuffer, (w * 2) / 3, 0,
                              w - (w * 2) / 3, h,
                              make_color(console_framebuffer, 70, 150, 255));
                    fill_rect(console_framebuffer, w / 2 - 40, h / 2 - 40,
                              80, 80,
                              make_color(console_framebuffer, 255, 210, 70));
                }
                status = "FRAMEBUFFER TEST: RGB BANDS (ANY KEY TO REDRAW)";
                tui_draw_frame(pane, selected, status);
                char dummy = 0;
                while (!serial_try_read_char(&dummy) &&
                       !keybord_try_read_char(&dummy)) {
                    __asm__ volatile("pause");
                }
            } else {
                const char* right_status[] = {
                    "CPU: X86-64 KERNEL",
                    "BOOT: LIMINE 64-BIT",
                    "VIDEO: 24-BIT OR 32-BIT FRAMEBUFFER",
                    "INPUT: POLLED PS/2 KEYBOARD",
                    "SERIAL: COM1 115200"
                };
                status = right_status[selected];
            }
        }
        tui_draw_frame(pane, selected, status);
    }
}

static void shell_write(const char* text) {
    serial_write(text);
    while (*text != '\0') {
        yeety_framebuffer_putc(*text++);
    }
}

static int shell_command_is(const char* command, const char* expected) {
    while (*command != '\0' && *expected != '\0') {
        char actual = *command++;
        if (actual >= 'a' && actual <= 'z') {
            actual = (char)(actual - 'a' + 'A');
        }
        if (actual != *expected++) {
            return 0;
        }
    }
    return *command == '\0' && *expected == '\0';
}

void kernel_panic_get_info(struct kernel_panic_info* info) {
    if (info == 0) {
        return;
    }

    info->limine_revision_ok = limine_base_revision[2] == 0;
    info->bss_zero = secret_counter == 0;
    info->framebuffer_available = console_framebuffer != 0;
    info->memory_map_available =
        limine_memmap_request.response != 0 &&
        limine_memmap_request.response->entries != 0;
}

void kernel_panic_serial_write(const char* text) {
    serial_write(text);
}

void kernel_panic_screen_clear(uint8_t red, uint8_t green, uint8_t blue) {
    if (console_framebuffer == 0) {
        return;
    }

    fill_rect(console_framebuffer, 0, 0, console_framebuffer->width,
              console_framebuffer->height,
              make_color(console_framebuffer, red, green, blue));
}

void kernel_panic_screen_fill(uint64_t x, uint64_t y, uint64_t width,
                              uint64_t height, uint8_t red, uint8_t green,
                              uint8_t blue) {
    if (console_framebuffer == 0) {
        return;
    }

    fill_rect(console_framebuffer, x, y, width, height,
              make_color(console_framebuffer, red, green, blue));
}

void kernel_panic_screen_text(uint64_t x, uint64_t y, const char* text,
                              uint8_t red, uint8_t green, uint8_t blue) {
    if (console_framebuffer == 0 || text == 0) {
        return;
    }

    draw_text(console_framebuffer, x, y, text,
              make_color(console_framebuffer, red, green, blue));
}

static void shell_execute(const char* command) {
    if (command[0] == '\0') {
        return;
    }
    if (shell_command_is(command, "HELP")) {
        shell_write("Commands: help clear info tuitest panic halt\r\n");
    } else if (shell_command_is(command, "CLEAR")) {
        yeety_framebuffer_clear();
        shell_write("Screen cleared.\r\n");
    } else if (shell_command_is(command, "INFO")) {
        shell_write("Linegoro OS 64-bit kernel\r\n");
    } else if (shell_command_is(command, "TUITEST")) {
        tui_run();
    } else if (shell_command_is(command, "PANIC")) {
        kernel_panic("MANUAL PANIC TEST");
    } else if (shell_command_is(command, "HALT")) {
        shell_write("Halting CPU.\r\n");
    } else {
        shell_write("Unknown command. Type help.\r\n");
    }
}

static void shell_run(void) {
    char command[64];
    uint64_t length = 0;

    if (!keybord_init()) {
        shell_write("PS/2 keyboard unavailable. Serial input is still active.\r\n");
    }
    shell_write("\r\nType help for commands.\r\n");
    shell_write("linegoro(predev)# ");

    for (;;) {
        char character = 0;
        if (!serial_try_read_char(&character) &&
            !keybord_try_read_char(&character)) {
            __asm__ volatile("pause");
            continue;
        }

        if (character == '\n') {
            shell_write("\r\n");
            command[length] = '\0';
            shell_execute(command);
            if (shell_command_is(command, "HALT")) {
                return;
            }
            length = 0;
            shell_write("yeety> ");
        } else if (character == '\b') {
            if (length > 0) {
                length--;
                shell_write("\b \b");
            }
        } else if (character >= ' ' && character <= '~' &&
                   length < sizeof(command) - 1) {
            command[length++] = character;
            char echo[2] = {character, '\0'};
            shell_write(echo);
        }
    }
}

__attribute__((noreturn))
void _start(void) {
    serial_init();
    struct yeety_boot_info boot_info = {
        .fb = 0,
        .limine_rev = limine_base_revision[2],
        .bss_counter = secret_counter,
        .memmap_entries = 0,
        .memmap_count = 0,
        .kernel_static_bytes = 0
    };

    struct limine_framebuffer_response* framebuffer_response =
        limine_framebuffer_request.response;
    if (framebuffer_response != 0 &&
        framebuffer_response->framebuffer_count > 0 &&
        framebuffer_response->framebuffers != 0) {
        boot_info.fb = framebuffer_response->framebuffers[0];
    }

    struct limine_memmap_response* memmap_response =
        limine_memmap_request.response;
    if (memmap_response != 0 && memmap_response->entries != 0) {
        boot_info.memmap_entries = memmap_response->entries;
        boot_info.memmap_count = memmap_response->entry_count;
    }

    serial_write("Limine booted the 64-bit C kernel\r\n");

    if (limine_base_revision[2] == 0 && secret_counter == 0) {
        serial_write("Limine protocol and BSS checks: PASSED\r\n");
        framebuffer_show("PASSED");
    } else {
        serial_write("Limine protocol or BSS check: FAILED\r\n");
        framebuffer_show("FAILED");
    }

    yeety_init_run(&boot_info);
    shell_run();

    // Tucked the CPU into bed forever
    for (;;) {
        __asm__ volatile("cli; hlt" : : : "memory");
    }
}
