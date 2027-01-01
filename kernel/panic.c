// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tino
//=========================================

//everyone OS MUST have a panic handler. anddd if not then kernel just pisses in the wind and reboot

#include "panic.h"

struct panic_registers {
    uint64_t rax;   // General-purpose register.
    uint64_t rbx;   // RBX. Don't ask what it was doing.
    uint64_t rcx;   // Counter register.
    uint64_t rdx;   // Data register.
    uint64_t rsi;   // Source index. Source of the problem?
    uint64_t rdi;   // Destination index.
    uint64_t rbp;   // Base pointer
    uint64_t rsp;   // Stack pointer. Hopefully still pointing somewhere.
    uint64_t rflags;// CPU flags.
    uint64_t rip;   // Instruction pointer. Where things went wrong.
    uint64_t cr2;   // Page fault address.
    uint64_t cr3;   // Page table base. At least memory has an address.
    uint64_t r8;    // Extra register. Extra problems.
    uint64_t r9;    // More storage for our mistakes.
    uint64_t r10;   // Still collecting evidence.
    uint64_t r11;   // The investigation continues.
    uint64_t r12
    uint64_t r13;   // Thirteen reasons why the kernel stopped.
    uint64_t r14; 
    uint64_t r15;   // Last register.
};

static void panic_capture_registers(struct panic_registers* registers) {
    // Take a snapshot before the kernel starts its eternal vacation.
#define CAPTURE_REGISTER(name) \
    __asm__ volatile("mov %%" #name ", %0" \
                     : "=m"(registers->name) : : "memory")

    // Collect the CPU's final words
    CAPTURE_REGISTER(rax);
    CAPTURE_REGISTER(rbx);
    CAPTURE_REGISTER(rcx);
    CAPTURE_REGISTER(rdx);
    CAPTURE_REGISTER(rsi);
    CAPTURE_REGISTER(rdi);
    CAPTURE_REGISTER(rbp);
    CAPTURE_REGISTER(rsp);
    CAPTURE_REGISTER(r8);
    CAPTURE_REGISTER(r9);
    CAPTURE_REGISTER(r10);
    CAPTURE_REGISTER(r11);
    CAPTURE_REGISTER(r12);
    CAPTURE_REGISTER(r13);
    CAPTURE_REGISTER(r14);
    CAPTURE_REGISTER(r15);
#undef CAPTURE_REGISTER

    uint64_t value;

    // CPU flags
    __asm__ volatile("pushfq; popq %0" : "=r"(value));
    registers->rflags = value;

    // Where did we come from?
    // Not a full exception frame, just the caller's return address.
    registers->rip = (uint64_t)(uintptr_t)__builtin_return_address(0);

    // CR2: the address involved in the last page fault.
    // Somebody touched memory they shouldn't have.
    __asm__ volatile("mov %%cr2, %0" : "=r"(value));
    registers->cr2 = value;

    __asm__ volatile("mov %%cr3, %0" : "=r"(value));
    registers->cr3 = value;
}

static void panic_write_hex(uint64_t value) {
    // Because printf is probably not invited to this crash scene.
    static const char digits[] = "0123456789ABCDEF";
    char text[19] = "0x0000000000000000";

    for (unsigned int i = 0; i < 16; i++) {
        unsigned int shift = (15 - i) * 4;
        text[i + 2] = digits[(value >> shift) & 0xF];
    }

    // Hexadecimal: the language of kernel suffering.
    kernel_panic_serial_write(text);
}

static void panic_write_register(const char* label, uint64_t value) {
    // Print the evidence
    kernel_panic_serial_write(label);
    kernel_panic_serial_write(": ");
    panic_write_hex(value);
    kernel_panic_serial_write("\r\n");
}

static void panic_draw_register(uint64_t x, uint64_t y, const char* label,
                                uint64_t value) {
    // The GUI department has arrived.
    // A kernel panic, but make it visually appealing
    static const char digits[] = "0123456789ABCDEF";
    char text[19] = "0x0000000000000000";

    for (unsigned int i = 0; i < 16; i++) {
        unsigned int shift = (15 - i) * 4;
        text[i + 2] = digits[(value >> shift) & 0xF];
    }

    // Pretty numbers won't fix the problem, but they look professional.
    kernel_panic_screen_text(x, y, label, 255, 190, 190);
    kernel_panic_screen_text(x + 54, y, text, 255, 240, 240);
}

static void panic_write_status(const char* label, int passed) {
    // Good news: something actually passed.
    kernel_panic_serial_write(label);
    kernel_panic_serial_write(passed ? "PASSED\r\n" : "FAILED\r\n");
}

__attribute__((noreturn))
void kernel_panic(const char* reason) {
    /*
     * THE FINAL MOMENT.
     * Stop everything.
     * Save what we can.
     */

    struct kernel_panic_info info;
    struct panic_registers registers;

    if (reason == 0) {
        // Even the panic forgot why it panicked.
        reason = "UNSPECIFIED";
    }

    // Disable interrupts.
    __asm__ volatile("cli" : : : "memory");

    kernel_panic_serial_write("\r\nPANIC: entering diagnostic handler\r\n");

    //freeze! 
    panic_capture_registers(&registers);
    kernel_panic_get_info(&info);

    // copy linux style panic message Tysm linus for the inspiration
    kernel_panic_serial_write("\r\nKernel panic - not syncing: ");
    kernel_panic_serial_write(reason);
    kernel_panic_serial_write("\r\n");

    // This is a software snapshot, NOT a real exception frame.
    // Don't let the debugger lie to you.
    kernel_panic_serial_write("Software panic snapshot (not an exception frame)\r\n");

    // REGISTER CRIME SCENE
    // All values
    panic_write_register("RIP", registers.rip);
    panic_write_register("RSP", registers.rsp);
    panic_write_register("RBP", registers.rbp);
    panic_write_register("RFLAGS", registers.rflags);
    panic_write_register("CR2", registers.cr2);
    panic_write_register("CR3", registers.cr3);
    panic_write_register("RAX", registers.rax);
    panic_write_register("RBX", registers.rbx);
    panic_write_register("RCX", registers.rcx);
    panic_write_register("RDX", registers.rdx);
    panic_write_register("RSI", registers.rsi);
    panic_write_register("RDI", registers.rdi);
    panic_write_register("R8", registers.r8);
    panic_write_register("R9", registers.r9);
    panic_write_register("R10", registers.r10);
    panic_write_register("R11", registers.r11);
    panic_write_register("R12", registers.r12);
    panic_write_register("R13", registers.r13);
    panic_write_register("R14", registers.r14);
    panic_write_register("R15", registers.r15);

    // Bootloader inspection.
    // why i add this? idk
    panic_write_status("LIMINE REVISION: ", info.limine_revision_ok);

    // BSS check.
    panic_write_status("BSS ZERO CHECK: ", info.bss_zero);

    kernel_panic_serial_write(info.framebuffer_available
        ? "FRAMEBUFFER: READY\r\n"
        : "FRAMEBUFFER: UNAVAILABLE\r\n");

    // Memory map inspection.
    // We need to know what memory we still own.
    kernel_panic_serial_write(info.memory_map_available
        ? "MEMORY MAP: READY\r\n"
        : "MEMORY MAP: UNAVAILABLE\r\n");

    if (info.framebuffer_available) {
        // THE BLUE SCREEN DEPARTMENT HAS BEEN REPLACED.
        // Welcome to the RED screen!!!
        kernel_panic_screen_clear(72, 0, 0);

        kernel_panic_screen_fill(32, 32, 720, 2, 255, 90, 90);

        kernel_panic_screen_text(48, 48,
            "KERNEL PANIC - NOT SYNCING", 255, 90, 90);

        kernel_panic_screen_text(48, 80, "REASON:", 255, 240, 240);
        kernel_panic_screen_text(96, 80, reason, 255, 240, 240);

        // Here comes the wall of hexadecimal.
        kernel_panic_screen_fill(32, 128, 720, 2, 255, 90, 90);

        // CPU registers i fuckking L.O.V.E numbers
        panic_draw_register(48, 144, "RIP", registers.rip);
        panic_draw_register(384, 144, "RSP", registers.rsp);
        panic_draw_register(48, 168, "RBP", registers.rbp);
        panic_draw_register(384, 168, "RFLAGS", registers.rflags);
        panic_draw_register(48, 192, "CR2", registers.cr2);
        panic_draw_register(384, 192, "CR3", registers.cr3);
        panic_draw_register(48, 216, "RAX", registers.rax);
        panic_draw_register(384, 216, "RBX", registers.rbx);
        panic_draw_register(48, 240, "RCX", registers.rcx);
        panic_draw_register(384, 240, "RDX", registers.rdx);
        panic_draw_register(48, 264, "RSI", registers.rsi);
        panic_draw_register(384, 264, "RDI", registers.rdi);
        panic_draw_register(48, 288, "R8", registers.r8);
        panic_draw_register(384, 288, "R9", registers.r9);
        panic_draw_register(48, 312, "R10", registers.r10);
        panic_draw_register(384, 312, "R11", registers.r11);
        panic_draw_register(48, 336, "R12", registers.r12);
        panic_draw_register(384, 336, "R13", registers.r13);
        panic_draw_register(48, 360, "R14", registers.r14);
        panic_draw_register(384, 360, "R15", registers.r15);

        kernel_panic_screen_fill(32, 392, 720, 2, 255, 90, 90);

        kernel_panic_screen_text(48, 408,
            info.limine_revision_ok
                ? "LIMINE REVISION: PASSED"
                : "LIMINE REVISION: FAILED",
            255, 240, 240);

        kernel_panic_screen_text(48, 432,
            info.bss_zero
                ? "BSS ZERO CHECK: PASSED"
                : "BSS ZERO CHECK: FAILED",
            255, 240, 240);

        kernel_panic_screen_text(48, 456, "FRAMEBUFFER: READY",
                                 255, 240, 240);

        kernel_panic_screen_text(48, 480,
            info.memory_map_available
                ? "MEMORY MAP: READY"
                : "MEMORY MAP: UNAVAILABLE",
            255, 240, 240);

        kernel_panic_screen_text(48, 512,
            "RIP IS CALLER RETURN ADDRESS; NO IDT FRAME",
            255, 240, 240);

        kernel_panic_screen_text(48, 544,
            "REBOOT REQUIRED", 255, 90, 90);
    }
    // The kernel has reached the end of panic hlt loop
    for (;;) {
        __asm__ volatile("hlt" : : : "memory");
    }
}