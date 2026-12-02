CC = i686-linux-gnu-gcc
LD = i686-linux-gnu-ld
AS = i686-linux-gnu-as
OBJCOPY = i686-linux-gnu-objcopy

NASM     := nasm
QEMU     := qemu-system-i386

TARGET   := snowa.bin
ISO      := snowa.iso
DISK     := fat16.img
BUILD    := build
GRUB_CFG := grub/grub.cfg

CFLAGS  := -std=gnu99 -ffreestanding -O2 -Wall -Wextra -Iinclude -fno-pie -fno-stack-protector
LDFLAGS := -T linker.ld -ffreestanding -O2 -nostdlib -no-pie
LIBS    := -lgcc

C_SRC    := $(shell find src -name '*.c')
NASM_SRC := boot.asm $(shell find src -name '*.asm')
GAS_SRC  := $(shell find src -name '*.s' -o -name '*.S')

OBJ := $(C_SRC:%.c=$(BUILD)/%.o) \
       $(NASM_SRC:%.asm=$(BUILD)/%.asm.o) \
       $(GAS_SRC:%=$(BUILD)/%.o)

.PHONY: all build iso disk run run-iso clean clean-disk

# По умолчанию собираем ISO и запускаем в QEMU вместе с диском FAT16
all: run-iso

build: $(TARGET)

$(TARGET): $(OBJ) linker.ld
	$(CC) $(LDFLAGS) -o $@ $(OBJ) $(LIBS)
	@grub-file --is-x86-multiboot $@ && echo "multiboot OK"

$(BUILD)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.asm.o: %.asm
	@mkdir -p $(@D)
	$(NASM) -f elf32 $< -o $@

$(BUILD)/%.s.o: %.s
	@mkdir -p $(@D)
	$(AS) -c $< -o $@

$(BUILD)/%.S.o: %.S
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

$(DISK):
	dd if=/dev/zero of=$(DISK) bs=1M count=32 status=none
	mkfs.fat -F 16 -n "SNOVA_DISK" $(DISK) >/dev/null

disk: $(DISK)

$(GRUB_CFG):
	@mkdir -p $(dir $@)
	@printf 'set timeout=0\nset default=0\nset gfxmode=1024x768x32\nset gfxpayload=keep\n\nmenuentry "SnowA OS" {\n    multiboot /boot/$(TARGET)\n    boot\n}\n' > $@

iso: $(ISO)

$(ISO): $(TARGET) $(GRUB_CFG)
	@mkdir -p $(BUILD)/iso/boot/grub
	cp $(TARGET) $(BUILD)/iso/boot/$(TARGET)
	cp $(GRUB_CFG) $(BUILD)/iso/boot/grub/grub.cfg
	grub-mkrescue -o $@ $(BUILD)/iso

run: $(TARGET) $(DISK)
	$(QEMU) -kernel $(TARGET) -drive file=$(DISK),format=raw,if=ide

run-iso: $(ISO) $(DISK)
	$(QEMU) -drive file=$(DISK),format=raw,if=ide,index=0,media=disk \
	        -drive file=$(ISO),format=raw,if=ide,index=2,media=cdrom \
	        -boot d

clean:
	rm -rf $(BUILD) $(TARGET) $(ISO)

clean-disk:
	rm -f $(DISK)