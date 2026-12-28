// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tino
//=========================================
//yeety cool name Ay? (pls say yes)
// Still zero [ OK ] / [FAIL] / [WARN] badges. Just facts and mild judgment. im not "make it 100x cooler"
//oh and let me tell you systemd is ass use openRC or anything but NOT systemd PLS

#include "yeety_init.h"
#include "keybord.h"

#define COM1 0x3F8

static void outb(uint16_t port, uint8_t value) {
    // Whispering bytes into hardware ports and hoping it listens
    __asm__ volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

static uint8_t inb(uint16_t port) {
    uint8_t value;
    __asm__ volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static void serial_putc(char c) {
    // Wait for COM1 to stop being dramatic (TX buffer empty)
    for (unsigned int retries = 0;
         retries < 100000 && (inb(COM1 + 5) & 0x20) == 0;
         retries++) {
    }
    outb(COM1, (uint8_t)c);
}

static void yeety_putc(char c) {
    serial_putc(c);
    yeety_framebuffer_putc(c);
}

static void yeety_log(const char* s) {
    for (const char* p = s; *p != '\0'; p++) {
        if (*p == '\n') {
            yeety_putc('\r');
        }
        yeety_putc(*p);
    }
}

static void yeety_log_u64(uint64_t value) {
    char buf[32];
    int i = 0;
    if (value == 0) {
        yeety_log("0");
        return;
    }
    while (value > 0 && i < (int)sizeof(buf)) {
        buf[i++] = (char)('0' + (value % 10));
        value /= 10;
    }
    while (i > 0) {
        yeety_putc(buf[--i]);
    }
}

static void cpuid_call(uint32_t leaf, uint32_t* eax, uint32_t* ebx,
                       uint32_t* ecx, uint32_t* edx) {
    uint32_t a = leaf, b = 0, c = 0, d = 0;
    __asm__ volatile("cpuid"
                     : "+a"(a), "=b"(b), "=c"(c), "=d"(d));
    *eax = a;
    *ebx = b;
    *ecx = c;
    *edx = d;
}

static void check_cpu(void) {
    uint32_t max_leaf = 0, ebx = 0, ecx = 0, edx = 0;
    cpuid_call(0, &max_leaf, &ebx, &ecx, &edx);

    // Asking the CPU "who are you?" in x86 dialect
    char vendor[13];
    *(uint32_t*)&vendor[0] = ebx;
    *(uint32_t*)&vendor[4] = edx;
    *(uint32_t*)&vendor[8] = ecx;
    vendor[12] = '\0';

    yeety_log("yeety cpu vendor ");
    yeety_log(vendor);
    yeety_log(" max_leaf ");
    yeety_log_u64(max_leaf);

    uint32_t max_ext = 0;
    cpuid_call(0x80000000U, &max_ext, &ebx, &ecx, &edx);
    if (max_ext >= 0x80000004U) {
        char brand[49];
        uint32_t* p = (uint32_t*)brand;
        for (uint32_t leaf = 0x80000002U; leaf <= 0x80000004U; leaf++) {
            cpuid_call(leaf, &p[0], &p[1], &p[2], &p[3]);
            p += 4;
        }
        brand[48] = '\0';

        // Skip leading spaces so QEMU/Intel/AMD strings look tidy
        const char* trimmed = brand;
        while (*trimmed == ' ') {
            trimmed++;
        }
        yeety_log(" model ");
        yeety_log(trimmed);
    }
    yeety_log("\n");
}

static void check_ram_usage(const struct yeety_boot_info* info) {
    uint64_t usable_bytes = 0;
    uint64_t non_usable_bytes = 0;

    if (info->memmap_entries != 0 && info->memmap_count > 0) {
        for (uint64_t i = 0; i < info->memmap_count; i++) {
            const struct yeety_memmap_entry* e = info->memmap_entries[i];
            if (e->type == 0) {
                usable_bytes += e->length;
            } else {
                non_usable_bytes += e->length;
            }
        }
    }

    uint64_t usable_mib = usable_bytes / (1024ULL * 1024ULL);
    uint64_t reserved_mib = non_usable_bytes / (1024ULL * 1024ULL);
    uint64_t kernel_kib = info->kernel_static_bytes / 1024ULL;

    // Counting our RAM before we inevitably leak it later
    yeety_log("yeety ram usable MiB ");
    yeety_log_u64(usable_mib);
    yeety_log(" reserved loader MiB ");
    yeety_log_u64(reserved_mib);
    yeety_log(" kernel static KiB ");
    yeety_log_u64(kernel_kib);
    yeety_log("\n");
}

static void check_keybord(void) {
    if (!keybord_init()) {
        yeety_log("yeety keybord init failed\n");
        return;
    }

    // Poke the keyboard controller to see if someone is actually typing
    int state = keybord_poll_check(50000);
    if (state == 2) {
        yeety_log("yeety keybord poll saw input\n");
    } else if (state == 1) {
        yeety_log("yeety keybord poll idle controller present\n");
    } else {
        yeety_log("yeety keybord poll no controller response\n");
    }
}

void yeety_init_run(const struct yeety_boot_info* info) {
    if (info == 0) {
        yeety_log("yeety boot_info missing\n");
        return;
    }

    yeety_log("yeety init checks begin\n");
    yeety_log("yeety limine rev ");
    yeety_log_u64(info->limine_rev);
    yeety_log(" bss zero ");
    // Verify Limine actually zeroed .bss instead of leaving spicy yammy garbage
    yeety_log_u64((uint64_t)(info->bss_counter == 0 ? 1 : 0));
    yeety_log("\n");

    check_cpu();
    check_ram_usage(info);
    check_keybord();

    yeety_log("yeety init checks done\n");
}