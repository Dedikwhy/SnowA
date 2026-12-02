#ifndef ATA_H
#define ATA_H

#include <stdint.h>

#define ATA_SECTOR_SIZE 512

int ata_init(void);
int ata_read_sectors(uint32_t lba, uint8_t sector_count, uint8_t* buf);
int ata_write_sectors(uint32_t lba, uint8_t sector_count, const uint8_t* buf);

#endif