// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tino
//==========================================
// keybord.c - Polled PS/2 keyboard driver for people who haven't built an IDT
// yet. Purely cooperative: if nobody taps a key, we don't throw a tantrum.
//FIXME: vmware dont like my keybord.c it dont work only in qemu 
// :(

#include "keybord.h"

#define PS2_DATA_PORT   0x60
#define PS2_STATUS_PORT 0x64
#define PS2_STAT_OBF    0x01  // Output buffer full (byte waiting to be read)
#define PS2_STAT_IBF    0x02  // Input buffer full (controller is busy)
#define PS2_TIMEOUT     100000U

static uint8_t g_shift_held = 0;
static uint8_t g_extended_scancode = 0;

static void outb(uint16_t port, uint8_t value) {
    __asm__ volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

static uint8_t inb(uint16_t port) {
    uint8_t value;
    __asm__ volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static int ps2_wait_input_empty(void) {
    for (unsigned int i = 0; i < PS2_TIMEOUT; i++) {
        if ((inb(PS2_STATUS_PORT) & PS2_STAT_IBF) == 0) {
            return 1;
        }
    }
    return 0;
}

static int ps2_wait_output_full(void) {
    for (unsigned int i = 0; i < PS2_TIMEOUT; i++) {
        if ((inb(PS2_STATUS_PORT) & PS2_STAT_OBF) != 0) {
            return 1;
        }
    }
    return 0;
}

static void ps2_drain_output(void) {
    for (unsigned int i = 0; i < 32; i++) {
        if ((inb(PS2_STATUS_PORT) & PS2_STAT_OBF) == 0) {
            break;
        }
        (void)inb(PS2_DATA_PORT);
    }
}

// Minimal PS/2 Set 1 scancode table (lowercase)
static const char scancode_lower[128] = {
    0,    27,  '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b', //lower dont works why????
    '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
    0,    'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`',
    0,    '\\','z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0,
    '*',  0,   ' '
};

static const char scancode_upper[128] = {
    0,    27,  '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', '\b',
    '\t', 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n',
    0,    'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~',
    0,    '|', 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>', '?', 0,
    '*',  0,   ' '
};

int keybord_init(void) {
    g_shift_held = 0;
    g_extended_scancode = 0;

    if (!keybord_controller_present() ||
        !ps2_wait_input_empty()) {
        return 0;
    }

    outb(PS2_STATUS_PORT, 0xAD);
    if (!ps2_wait_input_empty()) {
        return 0;
    }

    ps2_drain_output();
    outb(PS2_STATUS_PORT, 0x20);
    if (!ps2_wait_output_full()) {
        return 0;
    }

    uint8_t config = inb(PS2_DATA_PORT);
    config = (uint8_t)((config | 0x40) & (uint8_t)~0x13);

    if (!ps2_wait_input_empty()) {
        return 0;
    }
    outb(PS2_STATUS_PORT, 0x60);
    if (!ps2_wait_input_empty()) {
        return 0;
    }
    outb(PS2_DATA_PORT, config);
    if (!ps2_wait_input_empty()) {
        return 0;
    }

    outb(PS2_STATUS_PORT, 0xAE);
    if (!ps2_wait_input_empty()) {
        return 0;
    }
    ps2_drain_output();

    for (unsigned int attempt = 0; attempt < 3; attempt++) {
        if (!ps2_wait_input_empty()) {
            return 0;
        }
        outb(PS2_DATA_PORT, 0xF4);

        for (unsigned int i = 0; i < PS2_TIMEOUT; i++) {
            if ((inb(PS2_STATUS_PORT) & PS2_STAT_OBF) == 0) {
                continue;
            }

            uint8_t response = inb(PS2_DATA_PORT);
            if (response == 0xFA) {
                return 1;
            }
            if (response == 0xFE) {
                break;
            }
        }
    }

    return 0;
}

int keybord_controller_present(void) {
    uint8_t status = inb(PS2_STATUS_PORT);
    // 0xFF on an unpopulated bus usually means no controller responded.
    return (status != 0xFF) ? 1 : 0;
}

int keybord_try_read_char(char* out_char) {
    if ((inb(PS2_STATUS_PORT) & PS2_STAT_OBF) == 0) {
        return 0;
    }

    uint8_t sc = inb(PS2_DATA_PORT);

    if (sc == 0xE0) {
        g_extended_scancode = 1;
        return 0;
    }

    if (g_extended_scancode) {
        g_extended_scancode = 0;
        if ((sc & 0x80) == 0) {
            char ch = 0;
            if (sc == 0x48) {
                ch = (char)0x11;
            } else if (sc == 0x50) {
                ch = (char)0x12;
            } else if (sc == 0x4B) {
                ch = (char)0x13;
            } else if (sc == 0x4D) {
                ch = (char)0x14;
            }
            if (ch != 0 && out_char != 0) {
                *out_char = ch;
                return 1;
            }
        }
        return 0;
    }

    // Shift press / release tracking
    if (sc == 0x2A || sc == 0x36) {
        g_shift_held = 1;
        return 0;
    }
    if (sc == 0xAA || sc == 0xB6) {
        g_shift_held = 0;
        return 0;
    }

    // Ignore break codes (key releases) and extended prefixes
    if ((sc & 0x80) != 0 || sc == 0xE0 || sc == 0xE1) {
        return 0;
    }

    char ch = g_shift_held ? scancode_upper[sc] : scancode_lower[sc];
    if (ch == 0) {
        return 0;
    }

    if (out_char != 0) {
        *out_char = ch;
    }
    return 1;
}

int keybord_poll_check(unsigned int max_polls) {
    if (!keybord_controller_present()) {
        return 0;
    }

    for (unsigned int i = 0; i < max_polls; i++) {
        char ch = 0;
        if (keybord_try_read_char(&ch)) {
            // Saw a live keystroke during polling
            (void)ch;
            return 2;
        }
        outb(0x80, 0x00); // Tiny I/O delay so we don't spin too violently
    }

    return 1;
}