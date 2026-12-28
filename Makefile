ifeq ($(OS),Windows_NT)
CLANG := $(shell where clang 2>nul)
LDLLD := $(shell where ld.lld 2>nul)
QEMU := qemu-system-x86_64.exe
else
CLANG := $(shell command -v clang 2>/dev/null)
LDLLD := $(shell command -v ld.lld 2>/dev/null)
QEMU := qemu-system-x86_64
endif

CC := $(if $(CLANG),clang,gcc)
LD := $(if $(LDLLD),ld.lld,ld)

CFLAGS := -std=c11 -ffreestanding -fno-stack-protector -fno-pie -m64 \
          -mcmodel=kernel -mno-mmx -mno-sse -mno-sse2 -Wall -Wextra -Iinc
LDFLAGS := -nostdlib -static -no-pie -T linker.ld -z noexecstack

BUILD_DIR := build
ISO_DIR := $(BUILD_DIR)/iso_root
KERNEL := $(BUILD_DIR)/kernel.elf
ISO := linegoro-os.iso

SOURCES := kernel/kernel.c kernel/yeety_init.c driver/inout/keybord.c
OBJECTS := $(SOURCES:%.c=$(BUILD_DIR)/%.o)

.PHONY: all clean run iso limine limine-install limine-uninstall

all: iso

$(BUILD_DIR)/%.o: %.c
	@mkdir -p "$(@D)"
	$(CC) $(CFLAGS) -c "$<" -o "$@"

$(KERNEL): $(OBJECTS) linker.ld
	@mkdir -p "$(@D)"
	$(LD) $(LDFLAGS) $(OBJECTS) -o "$@"

limine:
	@if [ ! -f limine/limine-bios.sys ]; then \
		git clone https://codeberg.org/Limine/Limine.git --branch=v9.x-binary --depth=1 limine || exit $$?; \
	fi
	$(MAKE) -C limine

limine-install: limine
	@echo Limine installed in ./limine

limine-uninstall:
	rm -rf limine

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
	limine/limine bios-install "$(ISO)"

run: iso
	$(QEMU) -cdrom "$(ISO)" -m 256M -display gtk -serial stdio

clean:
	rm -rf build linegoro-os.iso
