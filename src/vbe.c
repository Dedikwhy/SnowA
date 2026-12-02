#include "vbe.h"

// ---------- Порты ввода-вывода ----------
static inline void outw(uint16_t port, uint16_t val) {
    __asm__ volatile ("outw %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint16_t inw(uint16_t port) {
    uint16_t ret;
    __asm__ volatile ("inw %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline void outl(uint16_t port, uint32_t val) {
    __asm__ volatile ("outl %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint32_t inl(uint16_t port) {
    uint32_t ret;
    __asm__ volatile ("inl %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

// ---------- PCI ----------
#define PCI_CONFIG_ADDR 0xCF8
#define PCI_CONFIG_DATA 0xCFC

static uint32_t pci_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t address = (1u << 31) |
                       ((uint32_t)bus << 16) |
                       ((uint32_t)slot << 11) |
                       ((uint32_t)func << 8) |
                       (offset & 0xFCu);
    outl(PCI_CONFIG_ADDR, address);
    return inl(PCI_CONFIG_DATA);
}

static int pci_find_vga(uint32_t *out_bar0) {
    for (uint8_t slot = 0; slot < 32; slot++) {
        uint32_t id = pci_read32(0, slot, 0, 0x00);
        if ((id & 0xFFFFu) == 0xFFFFu) {
            continue;
        }

        uint32_t classreg = pci_read32(0, slot, 0, 0x08);
        uint8_t class_code = (classreg >> 24) & 0xFFu;
        uint8_t subclass   = (classreg >> 16) & 0xFFu;

        // Display controller (0x03), VGA compatible (0x00)
        if (class_code == 0x03u && subclass == 0x00u) {
            uint32_t bar0 = pci_read32(0, slot, 0, 0x10);
            bar0 &= ~0xFu; // убираем биты флагов BAR
            if (bar0 != 0) {
                *out_bar0 = bar0;
                return 1;
            }
        }
    }
    return 0;
}

// ---------- Bochs / QEMU VBE DISPI ----------
#define VBE_DISPI_IOPORT_INDEX 0x01CE
#define VBE_DISPI_IOPORT_DATA  0x01CF

#define VBE_DISPI_INDEX_ID          0x00
#define VBE_DISPI_INDEX_XRES        0x01
#define VBE_DISPI_INDEX_YRES        0x02
#define VBE_DISPI_INDEX_BPP         0x03
#define VBE_DISPI_INDEX_ENABLE      0x04
#define VBE_DISPI_INDEX_BANK        0x05
#define VBE_DISPI_INDEX_VIRT_WIDTH  0x06
#define VBE_DISPI_INDEX_VIRT_HEIGHT 0x07
#define VBE_DISPI_INDEX_X_OFFSET    0x08
#define VBE_DISPI_INDEX_Y_OFFSET    0x09

#define VBE_DISPI_ID0 0xB0C0
#define VBE_DISPI_ID5 0xB0C5

#define VBE_DISPI_DISABLED    0x00
#define VBE_DISPI_ENABLED     0x01
#define VBE_DISPI_LFB_ENABLED 0x40

static void dispi_write(uint16_t index, uint16_t value) {
    outw(VBE_DISPI_IOPORT_INDEX, index);
    outw(VBE_DISPI_IOPORT_DATA, value);
}

void vbe_test(void) {
    if (!vbe_init(1024, 768, 32)) {
        // Если вернуло 0 — либо не -vga std в QEMU, либо не нашёлся PCI VGA
        return;
    }

    const vbe_info_t *vbe = vbe_get_info();
    uint32_t stride = vbe->pitch / 4; // сколько uint32_t в одной строке

    // Заливаем весь экран тёмно-синим цветом (0x001E3A5F)
    for (uint32_t y = 0; y < vbe->height; y++) {
        for (uint32_t x = 0; x < vbe->width; x++) {
            vbe->fb[y * stride + x] = 0x001E3A5F;
        }
    }

    // Рисуем белый квадрат 100x100 в углу для проверки координат
    for (uint32_t y = 20; y < 120; y++) {
        for (uint32_t x = 20; x < 120; x++) {
            vbe->fb[y * stride + x] = 0x00FFFFFF;
        }
    }
}

static uint16_t dispi_read(uint16_t index) {
    outw(VBE_DISPI_IOPORT_INDEX, index);
    return inw(VBE_DISPI_IOPORT_DATA);
}

static vbe_info_t g_vbe = {0, 0, 0, 0};

int vbe_init(uint32_t width, uint32_t height, uint32_t bpp) {
    uint32_t bar0 = 0;

    if (!pci_find_vga(&bar0)) {
        return 0;
    }

    // Поддерживаем только 32-битный цвет под uint32_t* fb из vbe.h
    if (bpp != 32 || width == 0 || height == 0 || width > 0xFFFFu || height > 0xFFFFu) {
        return 0;
    }

    uint16_t id = dispi_read(VBE_DISPI_INDEX_ID);
    if (id < VBE_DISPI_ID0 || id > VBE_DISPI_ID5) {
        return 0;
    }

    // Если карта поддерживает ID >= 0xB0C2, можно записать актуальный ID
    if (id >= 0xB0C2) {
        dispi_write(VBE_DISPI_INDEX_ID, id);
    }

    dispi_write(VBE_DISPI_INDEX_ENABLE, VBE_DISPI_DISABLED);
    dispi_write(VBE_DISPI_INDEX_XRES, (uint16_t)width);
    dispi_write(VBE_DISPI_INDEX_YRES, (uint16_t)height);
    dispi_write(VBE_DISPI_INDEX_BPP, (uint16_t)bpp);
    dispi_write(VBE_DISPI_INDEX_VIRT_WIDTH, (uint16_t)width);
    dispi_write(VBE_DISPI_INDEX_VIRT_HEIGHT, (uint16_t)height);
    dispi_write(VBE_DISPI_INDEX_X_OFFSET, 0);
    dispi_write(VBE_DISPI_INDEX_Y_OFFSET, 0);
    dispi_write(VBE_DISPI_INDEX_BANK, 0);
    dispi_write(VBE_DISPI_INDEX_ENABLE, VBE_DISPI_ENABLED | VBE_DISPI_LFB_ENABLED);

    g_vbe.fb     = (uint32_t *)(uintptr_t)bar0;
    g_vbe.width  = width;
    g_vbe.height = height;
    g_vbe.pitch  = width * (bpp / 8u);

    return 1;
}

const vbe_info_t *vbe_get_info(void) {
    return &g_vbe;
}