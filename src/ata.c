#include "ata.h"
#include "io.h"

#define ATA_PRIMARY_DATA       0x1F0
#define ATA_PRIMARY_ERR        0x1F1
#define ATA_PRIMARY_SEC_CNT    0x1F2
#define ATA_PRIMARY_LBA_LO     0x1F3
#define ATA_PRIMARY_LBA_MID    0x1F4
#define ATA_PRIMARY_LBA_HI     0x1F5
#define ATA_PRIMARY_DRIVE_HEAD 0x1F6
#define ATA_PRIMARY_STATUS_CMD 0x1F7
#define ATA_PRIMARY_ALT_STATUS 0x3F6

#define ATA_SR_BSY  0x80
#define ATA_SR_DRDY 0x40
#define ATA_SR_DRQ  0x08
#define ATA_SR_ERR  0x01

#define ATA_CMD_READ_PIO  0x20
#define ATA_CMD_WRITE_PIO 0x30
#define ATA_CMD_FLUSH_PIO 0xE7

static void ata_400ns_delay(void) {
    for (int i = 0; i < 4; i++) {
        inb(ATA_PRIMARY_ALT_STATUS);
    }
}

static int ata_wait_not_bsy(void) {
    for (uint32_t i = 0; i < 1000000; i++) {
        uint8_t st = inb(ATA_PRIMARY_STATUS_CMD);
        if (!(st & ATA_SR_BSY)) {
            return 0;
        }
    }
    return -1; // Таймаут: диск не отвечает
}

static int ata_wait_drq_or_err(void) {
    for (uint32_t i = 0; i < 1000000; i++) {
        uint8_t st = inb(ATA_PRIMARY_STATUS_CMD);
        if (st & ATA_SR_ERR) {
            return -1; // Ошибка контроллера/диска
        }
        if (!(st & ATA_SR_BSY) && (st & ATA_SR_DRQ)) {
            return 0; // Готов к чтению/записи слов по 16 бит
        }
    }
    return -1;
}

int ata_init(void) {
    // Выбор Primary Master (0xA0)
    outb(ATA_PRIMARY_DRIVE_HEAD, 0xA0);
    ata_400ns_delay();

    // Если на шине пусто (0xFF), диска нет
    if (inb(ATA_PRIMARY_STATUS_CMD) == 0xFF) {
        return -1;
    }
    return ata_wait_not_bsy();
}

int ata_read_sectors(uint32_t lba, uint8_t sector_count, uint8_t* buf) {
    if (!buf || sector_count == 0) return -1;
    if (ata_wait_not_bsy() != 0) return -1;

    // 0xE0 = LBA mode + Primary Master
    outb(ATA_PRIMARY_DRIVE_HEAD, (uint8_t)(0xE0 | ((lba >> 24) & 0x0F)));
    outb(ATA_PRIMARY_ERR, 0x00);
    outb(ATA_PRIMARY_SEC_CNT, sector_count);
    outb(ATA_PRIMARY_LBA_LO, (uint8_t)(lba & 0xFF));
    outb(ATA_PRIMARY_LBA_MID, (uint8_t)((lba >> 8) & 0xFF));
    outb(ATA_PRIMARY_LBA_HI, (uint8_t)((lba >> 16) & 0xFF));
    outb(ATA_PRIMARY_STATUS_CMD, ATA_CMD_READ_PIO);

    for (uint8_t s = 0; s < sector_count; s++) {
        if (ata_wait_drq_or_err() != 0) {
            return -1;
        }
        uint16_t* dst = (uint16_t*)(buf + (uint32_t)s * ATA_SECTOR_SIZE);
        for (int w = 0; w < 256; w++) {
            dst[w] = inw(ATA_PRIMARY_DATA);
        }
        ata_400ns_delay();
    }

    return 0;
}

int ata_write_sectors(uint32_t lba, uint8_t sector_count, const uint8_t* buf) {
    if (!buf || sector_count == 0) return -1;
    if (ata_wait_not_bsy() != 0) return -1;

    outb(ATA_PRIMARY_DRIVE_HEAD, (uint8_t)(0xE0 | ((lba >> 24) & 0x0F)));
    outb(ATA_PRIMARY_ERR, 0x00);
    outb(ATA_PRIMARY_SEC_CNT, sector_count);
    outb(ATA_PRIMARY_LBA_LO, (uint8_t)(lba & 0xFF));
    outb(ATA_PRIMARY_LBA_MID, (uint8_t)((lba >> 8) & 0xFF));
    outb(ATA_PRIMARY_LBA_HI, (uint8_t)((lba >> 16) & 0xFF));
    outb(ATA_PRIMARY_STATUS_CMD, ATA_CMD_WRITE_PIO);

    for (uint8_t s = 0; s < sector_count; s++) {
        if (ata_wait_drq_or_err() != 0) {
            return -1;
        }
        const uint16_t* src = (const uint16_t*)(buf + (uint32_t)s * ATA_SECTOR_SIZE);
        for (int w = 0; w < 256; w++) {
            outw(ATA_PRIMARY_DATA, src[w]);
        }
        ata_400ns_delay();
    }

    // Сброс кэша записи на диск
    outb(ATA_PRIMARY_STATUS_CMD, ATA_CMD_FLUSH_PIO);
    return ata_wait_not_bsy();
}