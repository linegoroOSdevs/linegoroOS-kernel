# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tino
#===================================
# this is makefile idk why i said it

ifeq ($(OS),Windows_NT)
# Windows or Winbloat
CLANG := $(shell where clang 2>nul)
LDLLD := $(shell where ld.lld 2>nul)
QEMU := qemu-system-x86_64.exe
else
# Linux
CLANG := $(shell command -v clang 2>/dev/null)
LDLLD := $(shell command -v ld.lld 2>/dev/null)
QEMU := qemu-system-x86_64
endif

# Pick a compiler. We don't discriminate.
CC := $(if $(CLANG),clang,gcc)

# LLD if available, otherwise the traditional linker.
# Linker... don't turn my kernel into modern art.
LD := $(if $(LDLLD),ld.lld,ld)

# Kernel compilation flags.
CFLAGS := -std=c11 -ffreestanding -fno-stack-protector -fno-pie -m64 \
          -mcmodel=kernel -mno-mmx -mno-sse -mno-sse2 -Wall -Wextra -Iinc

# Linker flags.
# If this section is wrong, the kernel becomes a decorative file.
LDFLAGS := -nostdlib -static -no-pie -T linker.ld -z noexecstack

# Build directories. Keep the mess contained.
BUILD_DIR := build
ISO_DIR := $(BUILD_DIR)/iso_root
KERNEL := $(BUILD_DIR)/kernel.elf
ISO := linegoro-os.iso

# Source files.
# Yes keyboard is spelled keybord.
SOURCES := kernel/kernel.c kernel/panic.c kernel/yeety_init.c driver/inout/keybord.c
OBJECTS := $(SOURCES:%.c=$(BUILD_DIR)/%.o)

# Make commands. Please behave.
.PHONY: all clean run iso limine limine-install limine-uninstall

all: iso

# Compile C into object files.
# One file at a time.
$(BUILD_DIR)/%.o: %.c
	@mkdir -p "$(@D)"
	$(CC) $(CFLAGS) -c "$<" -o "$@"

# Link all objects into the kernel.
# This is where all my mistakes become one ELF.
$(KERNEL): $(OBJECTS) linker.ld
	@mkdir -p "$(@D)"
	$(LD) $(LDFLAGS) $(OBJECTS) -o "$@"

# Get Limine.
# I cant write my own bootloader asm some shit welcome,
limine:
	@if [ ! -f limine/limine-bios.sys ]; then \
		git clone https://codeberg.org/Limine/Limine.git --branch=v9.x-binary --depth=1 limine || exit $$?; \
	fi
	$(MAKE) -C limine

limine-install: limine
	@echo Limine installed in ./limine

limine-uninstall:
	rm -rf limine

# Build the ISO.
# BIOS AND UEFI. DOUBLE THE BOOT METHODS, DOUBLE THE BUGS. YAY
iso: limine $(KERNEL)
	@mkdir -p "$(ISO_DIR)/boot"
	@cp "$(KERNEL)" "$(ISO_DIR)/boot/kernel.elf"
	@cp "kernel/logo/logo2.bmp" "$(ISO_DIR)/boot/logo2.bmp"
	@cp limine.conf "$(ISO_DIR)/limine.conf"
	cp limine/limine-bios.sys limine/limine-bios-cd.bin limine/limine-uefi-cd.bin "$(ISO_DIR)/"
	mkdir -p "$(ISO_DIR)/EFI/BOOT"
	cp limine/BOOTX64.EFI "$(ISO_DIR)/EFI/BOOT/BOOTX64.EFI"
	cp limine/BOOTIA32.EFI "$(ISO_DIR)/EFI/BOOT/BOOTIA32.EFI"

	xorriso -as mkisofs -b limine-bios-cd.bin \
		-no-emul-boot -boot-load-size 4 -boot-info-table \
		--efi-boot limine-uefi-cd.bin -efi-boot-part \
		--efi-boot-image --protective-msdos-label \
		"$(ISO_DIR)" -o "$(ISO)"

	# Install the BIOS bootloader.
	# One last thing between me and a bootable operating system.
	limine/limine bios-install "$(ISO)"

# Launch the OS.
# If QEMU crashes, it's a OOM.
# If the kernel crashes, it's a bug.
# If both crash, fuck.
run: iso
	$(QEMU) -cdrom "$(ISO)" -m 256M -display gtk -serial stdio

# Delete generated files
clean:
	rm -rf build linegoro-os.iso

#ok here how to checkmate in 4:
#check in 4: e4 e5 Bc4 Nc6 Qh5 Nf6 Qxf7# checkmate in 4 moves why do i add this