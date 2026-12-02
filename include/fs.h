#ifndef FS_H
#define FS_H

typedef unsigned char      uint8_t;
typedef unsigned short     uint16_t;
typedef unsigned int       uint32_t;

#ifndef NULL
#define NULL ((void *)0)
#endif

#define SECTOR_SIZE        512
#define SECTORS_PER_CLUST  1
#define CLUSTER_SIZE       (SECTOR_SIZE * SECTORS_PER_CLUST)
#define TOTAL_CLUSTERS     256
#define ROOT_CLUSTER       2

// Значения таблицы FAT16
#define FAT_FREE           0x0000
#define FAT_RESERVED       0x0001
#define FAT_EOC            0xFFFF

// Атрибуты записей каталога
#define ATTR_READ_ONLY     0x01
#define ATTR_HIDDEN        0x02
#define ATTR_SYSTEM        0x04
#define ATTR_DIRECTORY     0x10
#define ATTR_ARCHIVE       0x20

typedef struct {
    char     name[8];
    char     ext[3];
    uint8_t  attr;
    uint8_t  reserved;
    uint8_t  create_time_ms;
    uint16_t create_time;
    uint16_t create_date;
    uint16_t access_date;
    uint16_t first_clust_hi;
    uint16_t write_time;
    uint16_t write_date;
    uint16_t first_clust;
    uint32_t file_size;
} __attribute__((packed)) fat_dir_entry_t;

#define ENTRIES_PER_CLUST (CLUSTER_SIZE / sizeof(fat_dir_entry_t))

void     fs_init(void);
void     fs_list(uint16_t dir_cluster);
int      fs_create(uint16_t dir_cluster, const char *filename);
int      fs_write(uint16_t dir_cluster, const char *filename, const char *data, uint32_t len);
int      fs_read(uint16_t dir_cluster, const char *filename, char *out_buf, uint32_t max_len);
int      fs_remove(uint16_t dir_cluster, const char *filename);
int      fs_mkdir(uint16_t dir_cluster, const char *dirname);
uint16_t fs_cd(uint16_t current_cluster, const char *dirname, char *current_path, uint32_t path_max);

#endif