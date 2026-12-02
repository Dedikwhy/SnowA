#include "fs.h"
#include "ata.h"
#include "terminal.h"

typedef struct {
    uint16_t bytes_per_sector;
    uint8_t  sectors_per_cluster;
    uint16_t reserved_sectors;
    uint8_t  num_fats;
    uint16_t root_entries;
    uint16_t sectors_per_fat;
    uint32_t cluster_size;

    uint32_t fat_start_lba;
    uint32_t root_start_lba;
    uint32_t root_sectors;
    uint32_t data_start_lba;
    uint32_t total_clusters;
    uint8_t  ready;
} disk_fat16_t;

static disk_fat16_t g_fat;
static uint8_t sec_buf[ATA_SECTOR_SIZE];
static uint8_t clust_buf[4096]; // Поддерживает кластеры до 4 КБ (8 секторов)

static uint16_t rd16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static void wr16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
}

static int is_eoc(uint16_t val) {
    return val >= 0xFFF8;
}

static uint32_t cluster_to_lba(uint16_t cluster) {
    if (cluster < 2) return g_fat.root_start_lba;
    return g_fat.data_start_lba + (uint32_t)(cluster - 2) * g_fat.sectors_per_cluster;
}

static int read_cluster(uint16_t cluster, uint8_t *buf) {
    if (!g_fat.ready || g_fat.cluster_size > sizeof(clust_buf)) return -1;
    if (cluster < 2) {
        // Корневой каталог на FAT16 читается отдельно через root_start_lba
        return -1;
    }
    uint32_t lba = cluster_to_lba(cluster);
    return ata_read_sectors(lba, g_fat.sectors_per_cluster, buf);
}

static int write_cluster(uint16_t cluster, const uint8_t *buf) {
    if (!g_fat.ready || g_fat.cluster_size > sizeof(clust_buf)) return -1;
    if (cluster < 2) return -1;
    uint32_t lba = cluster_to_lba(cluster);
    return ata_write_sectors(lba, g_fat.sectors_per_cluster, buf);
}

static int fat_get_entry(uint16_t cluster, uint16_t *out_val) {
    if (!g_fat.ready || !out_val) return -1;
    uint32_t byte_off = (uint32_t)cluster * 2;
    uint32_t lba = g_fat.fat_start_lba + (byte_off / g_fat.bytes_per_sector);
    uint32_t off_in_sec = byte_off % g_fat.bytes_per_sector;

    if (ata_read_sectors(lba, 1, sec_buf) != 0) return -1;
    *out_val = rd16(&sec_buf[off_in_sec]);
    return 0;
}

static int fat_set_entry(uint16_t cluster, uint16_t val) {
    if (!g_fat.ready) return -1;
    uint32_t byte_off = (uint32_t)cluster * 2;
    uint32_t off_in_sec = byte_off % g_fat.bytes_per_sector;
    uint32_t sec_rel = byte_off / g_fat.bytes_per_sector;

    // Обновляем все копии FAT (обычно 2)
    for (uint8_t f = 0; f < g_fat.num_fats; f++) {
        uint32_t lba = g_fat.fat_start_lba + (uint32_t)f * g_fat.sectors_per_fat + sec_rel;
        if (ata_read_sectors(lba, 1, sec_buf) != 0) return -1;
        wr16(&sec_buf[off_in_sec], val);
        if (ata_write_sectors(lba, 1, sec_buf) != 0) return -1;
    }
    return 0;
}

// --- Локальные функции работы с памятью и строками ---

static int fat_strcmp(const char *a, const char *b) {
    while (*a && (*a == *b)) {
        a++;
        b++;
    }
    return (int)((uint8_t)(*a) - (uint8_t)(*b));
}

static uint32_t fat_strlen(const char *s) {
    uint32_t len = 0;
    while (s[len] != '\0') len++;
    return len;
}

static void fat_strcat(char *dst, const char *src) {
    uint32_t i = 0;
    while (dst[i] != '\0') i++;
    uint32_t j = 0;
    while (src[j] != '\0') {
        dst[i++] = src[j++];
    }
    dst[i] = '\0';
}

static void fat_memset(void *dst, uint8_t val, uint32_t len) {
    uint8_t *p = (uint8_t *)dst;
    for (uint32_t i = 0; i < len; i++) p[i] = val;
}

static void fat_memcpy(void *dst, const void *src, uint32_t len) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (uint32_t i = 0; i < len; i++) d[i] = s[i];
}

static char to_upper(char c) {
    if (c >= 'a' && c <= 'z') return (char)(c - 32);
    return c;
}

static void format_to_83(const char *input, char name[8], char ext[3]) {
    for (int i = 0; i < 8; i++) name[i] = ' ';
    for (int i = 0; i < 3; i++) ext[i] = ' ';

    if (fat_strcmp(input, ".") == 0) {
        name[0] = '.';
        return;
    }
    if (fat_strcmp(input, "..") == 0) {
        name[0] = '.';
        name[1] = '.';
        return;
    }

    int i = 0, j = 0;
    while (input[i] != '\0' && input[i] != '.' && j < 8) {
        name[j++] = to_upper(input[i++]);
    }
    while (input[i] != '\0' && input[i] != '.') i++;
    if (input[i] == '.') {
        i++;
        j = 0;
        while (input[i] != '\0' && j < 3) {
            ext[j++] = to_upper(input[i++]);
        }
    }
}

static void format_from_83(const fat_dir_entry_t *e, char out[13]) {
    int pos = 0;
    for (int i = 0; i < 8 && e->name[i] != ' '; i++) {
        out[pos++] = e->name[i];
    }
    if (e->ext[0] != ' ') {
        out[pos++] = '.';
        for (int i = 0; i < 3 && e->ext[i] != ' '; i++) {
            out[pos++] = e->ext[i];
        }
    }
    out[pos] = '\0';
}

static uint16_t alloc_cluster(void) {
    for (uint32_t c = 2; c < g_fat.total_clusters + 2; c++) {
        uint16_t val = 0;
        if (fat_get_entry((uint16_t)c, &val) != 0) return 0;
        if (val == 0x0000) {
            if (fat_set_entry((uint16_t)c, 0xFFFF) != 0) return 0;
            fat_memset(clust_buf, 0, g_fat.cluster_size);
            if (write_cluster((uint16_t)c, clust_buf) != 0) return 0;
            return (uint16_t)c;
        }
    }
    return 0;
}

static void free_chain(uint16_t start_cluster) {
    uint16_t curr = start_cluster;
    while (curr >= 2 && curr < g_fat.total_clusters + 2) {
        uint16_t next = 0xFFFF;
        if (fat_get_entry(curr, &next) != 0) break;
        fat_set_entry(curr, 0x0000);
        if (next == 0x0000 || is_eoc(next)) break;
        curr = next;
    }
}

// --- Работа с записями каталогов (корень и подкаталоги) ---

typedef struct {
    int is_root;
    uint16_t dir_cluster;
    uint32_t sector_idx;
    uint32_t entry_idx_in_sec;
    fat_dir_entry_t entry;
} dir_slot_t;

static int match_83(const fat_dir_entry_t *e, const char name[8], const char ext[3]) {
    if (e->name[0] == 0x00 || (uint8_t)e->name[0] == 0xE5) return 0;
    if ((e->attr & 0x08) != 0) return 0; // Пропускаем метку тома
    for (int k = 0; k < 8; k++) if (e->name[k] != name[k]) return 0;
    for (int k = 0; k < 3; k++) if (e->ext[k] != ext[k]) return 0;
    return 1;
}

static int find_dir_slot(uint16_t dir_cluster, const char *filename, dir_slot_t *out_slot) {
    char target_name[8], target_ext[3];
    format_to_83(filename, target_name, target_ext);

    if (dir_cluster == 0 || dir_cluster == ROOT_CLUSTER) {
        for (uint32_t s = 0; s < g_fat.root_sectors; s++) {
            if (ata_read_sectors(g_fat.root_start_lba + s, 1, sec_buf) != 0) return -1;
            fat_dir_entry_t *entries = (fat_dir_entry_t *)sec_buf;
            uint32_t per_sec = g_fat.bytes_per_sector / sizeof(fat_dir_entry_t);
            for (uint32_t i = 0; i < per_sec; i++) {
                if (entries[i].name[0] == 0x00) return -1;
                if (match_83(&entries[i], target_name, target_ext)) {
                    if (out_slot) {
                        out_slot->is_root = 1;
                        out_slot->dir_cluster = ROOT_CLUSTER;
                        out_slot->sector_idx = s;
                        out_slot->entry_idx_in_sec = i;
                        out_slot->entry = entries[i];
                    }
                    return 0;
                }
            }
        }
        return -1;
    }

    uint16_t curr = dir_cluster;
    while (curr >= 2 && !is_eoc(curr)) {
        uint32_t base_lba = cluster_to_lba(curr);
        for (uint8_t s = 0; s < g_fat.sectors_per_cluster; s++) {
            if (ata_read_sectors(base_lba + s, 1, sec_buf) != 0) return -1;
            fat_dir_entry_t *entries = (fat_dir_entry_t *)sec_buf;
            uint32_t per_sec = g_fat.bytes_per_sector / sizeof(fat_dir_entry_t);
            for (uint32_t i = 0; i < per_sec; i++) {
                if (entries[i].name[0] == 0x00) return -1;
                if (match_83(&entries[i], target_name, target_ext)) {
                    if (out_slot) {
                        out_slot->is_root = 0;
                        out_slot->dir_cluster = curr;
                        out_slot->sector_idx = s;
                        out_slot->entry_idx_in_sec = i;
                        out_slot->entry = entries[i];
                    }
                    return 0;
                }
            }
        }
        uint16_t next = 0xFFFF;
        if (fat_get_entry(curr, &next) != 0) return -1;
        curr = next;
    }
    return -1;
}

static int write_dir_slot(const dir_slot_t *slot) {
    uint32_t lba = slot->is_root
        ? (g_fat.root_start_lba + slot->sector_idx)
        : (cluster_to_lba(slot->dir_cluster) + slot->sector_idx);

    if (ata_read_sectors(lba, 1, sec_buf) != 0) return -1;
    fat_dir_entry_t *entries = (fat_dir_entry_t *)sec_buf;
    entries[slot->entry_idx_in_sec] = slot->entry;
    return ata_write_sectors(lba, 1, sec_buf);
}

static int alloc_dir_slot(uint16_t dir_cluster, dir_slot_t *out_slot) {
    uint32_t per_sec = g_fat.bytes_per_sector / sizeof(fat_dir_entry_t);

    if (dir_cluster == 0 || dir_cluster == ROOT_CLUSTER) {
        for (uint32_t s = 0; s < g_fat.root_sectors; s++) {
            if (ata_read_sectors(g_fat.root_start_lba + s, 1, sec_buf) != 0) return -1;
            fat_dir_entry_t *entries = (fat_dir_entry_t *)sec_buf;
            for (uint32_t i = 0; i < per_sec; i++) {
                if (entries[i].name[0] == 0x00 || (uint8_t)entries[i].name[0] == 0xE5) {
                    out_slot->is_root = 1;
                    out_slot->dir_cluster = ROOT_CLUSTER;
                    out_slot->sector_idx = s;
                    out_slot->entry_idx_in_sec = i;
                    return 0;
                }
            }
        }
        return -1;
    }

    uint16_t curr = dir_cluster;
    while (1) {
        uint32_t base_lba = cluster_to_lba(curr);
        for (uint8_t s = 0; s < g_fat.sectors_per_cluster; s++) {
            if (ata_read_sectors(base_lba + s, 1, sec_buf) != 0) return -1;
            fat_dir_entry_t *entries = (fat_dir_entry_t *)sec_buf;
            for (uint32_t i = 0; i < per_sec; i++) {
                if (entries[i].name[0] == 0x00 || (uint8_t)entries[i].name[0] == 0xE5) {
                    out_slot->is_root = 0;
                    out_slot->dir_cluster = curr;
                    out_slot->sector_idx = s;
                    out_slot->entry_idx_in_sec = i;
                    return 0;
                }
            }
        }
        uint16_t next = 0xFFFF;
        if (fat_get_entry(curr, &next) != 0) return -1;
        if (is_eoc(next)) {
            uint16_t new_c = alloc_cluster();
            if (new_c == 0) return -1;
            if (fat_set_entry(curr, new_c) != 0) return -1;
            curr = new_c;
        } else {
            curr = next;
        }
    }
}

// --- Публичный API файловой системы ---

void fs_init(void) {
    g_fat.ready = 0;
    if (ata_init() != 0) {
        print("FS: ATA drive not found\n");
        return;
    }
    if (ata_read_sectors(0, 1, sec_buf) != 0) {
        print("FS: failed to read boot sector\n");
        return;
    }
    if (sec_buf[510] != 0x55 || sec_buf[511] != 0xAA) {
        print("FS: invalid boot signature\n");
        return;
    }

    g_fat.bytes_per_sector    = rd16(&sec_buf[11]);
    g_fat.sectors_per_cluster = sec_buf[13];
    g_fat.reserved_sectors    = rd16(&sec_buf[14]);
    g_fat.num_fats            = sec_buf[16];
    g_fat.root_entries        = rd16(&sec_buf[17]);
    uint16_t total_sec_16     = rd16(&sec_buf[19]);
    g_fat.sectors_per_fat     = rd16(&sec_buf[22]);
    uint32_t total_sec_32     = (uint32_t)sec_buf[32] | ((uint32_t)sec_buf[33] << 8) |
                                ((uint32_t)sec_buf[34] << 16) | ((uint32_t)sec_buf[35] << 24);

    if (g_fat.bytes_per_sector != 512 || g_fat.sectors_per_cluster == 0) {
        print("FS: unsupported BPB geometry\n");
        return;
    }

    g_fat.cluster_size   = (uint32_t)g_fat.bytes_per_sector * g_fat.sectors_per_cluster;
    g_fat.fat_start_lba  = g_fat.reserved_sectors;
    g_fat.root_start_lba = g_fat.fat_start_lba + (uint32_t)g_fat.num_fats * g_fat.sectors_per_fat;
    g_fat.root_sectors   = ((uint32_t)g_fat.root_entries * 32 + 511) / 512;
    g_fat.data_start_lba = g_fat.root_start_lba + g_fat.root_sectors;

    uint32_t total_sectors = (total_sec_16 != 0) ? total_sec_16 : total_sec_32;
    uint32_t data_sectors  = (total_sectors > g_fat.data_start_lba) ? (total_sectors - g_fat.data_start_lba) : 0;
    g_fat.total_clusters = data_sectors / g_fat.sectors_per_cluster;
    g_fat.ready = 1;
    print("FS: FAT16 mounted (%d clusters)\n", g_fat.total_clusters);
}

void fs_list(uint16_t dir_cluster) {
    if (!g_fat.ready) {
        print("FS: not ready\n");
        return;
    }
    print("--- FAT16 Disk Directory (cluster %d) ---\n", dir_cluster);
    int count = 0;
    uint32_t per_sec = g_fat.bytes_per_sector / sizeof(fat_dir_entry_t);

    if (dir_cluster == 0 || dir_cluster == ROOT_CLUSTER) {
        for (uint32_t s = 0; s < g_fat.root_sectors; s++) {
            if (ata_read_sectors(g_fat.root_start_lba + s, 1, sec_buf) != 0) break;
            fat_dir_entry_t *entries = (fat_dir_entry_t *)sec_buf;
            for (uint32_t i = 0; i < per_sec; i++) {
                if (entries[i].name[0] == 0x00) goto done;
                if ((uint8_t)entries[i].name[0] == 0xE5 || (entries[i].attr & 0x08)) continue;

                char readable[13];
                format_from_83(&entries[i], readable);
                print("  %s %s (%d bytes, clust %d)\n",
                      readable,
                      (entries[i].attr & ATTR_DIRECTORY) ? "[DIR]" : "",
                      entries[i].file_size,
                      entries[i].first_clust);
                count++;
            }
        }
        goto done;
    }

    uint16_t curr = dir_cluster;
    while (curr >= 2 && !is_eoc(curr)) {
        uint32_t base_lba = cluster_to_lba(curr);
        for (uint8_t s = 0; s < g_fat.sectors_per_cluster; s++) {
            if (ata_read_sectors(base_lba + s, 1, sec_buf) != 0) goto done;
            fat_dir_entry_t *entries = (fat_dir_entry_t *)sec_buf;
            for (uint32_t i = 0; i < per_sec; i++) {
                if (entries[i].name[0] == 0x00) goto done;
                if ((uint8_t)entries[i].name[0] == 0xE5 || (entries[i].attr & 0x08)) continue;

                char readable[13];
                format_from_83(&entries[i], readable);
                print("  %s %s (%d bytes, clust %d)\n",
                      readable,
                      (entries[i].attr & ATTR_DIRECTORY) ? "[DIR]" : "",
                      entries[i].file_size,
                      entries[i].first_clust);
                count++;
            }
        }
        uint16_t next = 0xFFFF;
        if (fat_get_entry(curr, &next) != 0) break;
        curr = next;
    }

done:
    if (count == 0) print("  (empty)\n");
}

int fs_create(uint16_t dir_cluster, const char *filename) {
    if (!g_fat.ready || !filename || filename[0] == '\0') return -1;
    if (find_dir_slot(dir_cluster, filename, NULL) == 0) return -1;

    dir_slot_t slot;
    if (alloc_dir_slot(dir_cluster, &slot) != 0) return -2;

    fat_memset(&slot.entry, 0, sizeof(fat_dir_entry_t));
    format_to_83(filename, slot.entry.name, slot.entry.ext);
    slot.entry.attr = ATTR_ARCHIVE;
    slot.entry.first_clust = 0;
    slot.entry.file_size = 0;
    return write_dir_slot(&slot);
}

int fs_write(uint16_t dir_cluster, const char *filename, const char *data, uint32_t len) {
    if (!g_fat.ready) return -1;
    dir_slot_t slot;
    if (find_dir_slot(dir_cluster, filename, &slot) != 0) return -1;
    if (slot.entry.attr & ATTR_DIRECTORY) return -1;

    if (slot.entry.first_clust >= 2) {
        free_chain(slot.entry.first_clust);
        slot.entry.first_clust = 0;
        slot.entry.file_size = 0;
    }

    if (len == 0) {
        write_dir_slot(&slot);
        return 0;
    }

    uint32_t bytes_written = 0;
    uint16_t prev_clust = 0;

    while (bytes_written < len) {
        uint16_t new_clust = alloc_cluster();
        if (new_clust == 0) break;

        if (prev_clust == 0) {
            slot.entry.first_clust = new_clust;
        } else {
            fat_set_entry(prev_clust, new_clust);
        }

        uint32_t chunk = len - bytes_written;
        if (chunk > g_fat.cluster_size) chunk = g_fat.cluster_size;

        fat_memset(clust_buf, 0, g_fat.cluster_size);
        fat_memcpy(clust_buf, data + bytes_written, chunk);
        if (write_cluster(new_clust, clust_buf) != 0) break;

        bytes_written += chunk;
        prev_clust = new_clust;
    }

    slot.entry.file_size = bytes_written;
    if (write_dir_slot(&slot) != 0) return -1;
    return (int)bytes_written;
}

int fs_read(uint16_t dir_cluster, const char *filename, char *out_buf, uint32_t max_len) {
    if (!g_fat.ready || !out_buf || max_len == 0) return -1;
    dir_slot_t slot;
    if (find_dir_slot(dir_cluster, filename, &slot) != 0) return -1;
    if (slot.entry.attr & ATTR_DIRECTORY) return -1;

    uint32_t to_read = slot.entry.file_size;
    if (to_read > max_len - 1) to_read = max_len - 1;

    uint32_t bytes_read = 0;
    uint16_t curr = slot.entry.first_clust;

    while (bytes_read < to_read && curr >= 2 && !is_eoc(curr)) {
        if (read_cluster(curr, clust_buf) != 0) break;

        uint32_t chunk = to_read - bytes_read;
        if (chunk > g_fat.cluster_size) chunk = g_fat.cluster_size;

        fat_memcpy(out_buf + bytes_read, clust_buf, chunk);
        bytes_read += chunk;

        uint16_t next = 0xFFFF;
        if (fat_get_entry(curr, &next) != 0) break;
        curr = next;
    }

    out_buf[bytes_read] = '\0';
    return (int)bytes_read;
}

int fs_remove(uint16_t dir_cluster, const char *filename) {
    if (!g_fat.ready || !filename) return -1;
    if (fat_strcmp(filename, ".") == 0 || fat_strcmp(filename, "..") == 0) return -1;

    dir_slot_t slot;
    if (find_dir_slot(dir_cluster, filename, &slot) != 0) return -1;

    if (slot.entry.first_clust >= 2) {
        free_chain(slot.entry.first_clust);
    }

    slot.entry.name[0] = (char)0xE5;
    return write_dir_slot(&slot);
}

int fs_mkdir(uint16_t dir_cluster, const char *dirname) {
    if (!g_fat.ready || !dirname || dirname[0] == '\0') return -1;
    if (find_dir_slot(dir_cluster, dirname, NULL) == 0) return -2;

    uint16_t new_dir_clust = alloc_cluster();
    if (new_dir_clust == 0) return -1;

    dir_slot_t slot;
    if (alloc_dir_slot(dir_cluster, &slot) != 0) {
        free_chain(new_dir_clust);
        return -1;
    }

    fat_memset(&slot.entry, 0, sizeof(fat_dir_entry_t));
    format_to_83(dirname, slot.entry.name, slot.entry.ext);
    slot.entry.attr = ATTR_DIRECTORY;
    slot.entry.first_clust = new_dir_clust;
    slot.entry.file_size = 0;
    if (write_dir_slot(&slot) != 0) {
        free_chain(new_dir_clust);
        return -1;
    }

    fat_memset(clust_buf, 0, g_fat.cluster_size);
    fat_dir_entry_t *sub = (fat_dir_entry_t *)clust_buf;

    format_to_83(".", sub[0].name, sub[0].ext);
    sub[0].attr = ATTR_DIRECTORY;
    sub[0].first_clust = new_dir_clust;

    format_to_83("..", sub[1].name, sub[1].ext);
    sub[1].attr = ATTR_DIRECTORY;
    sub[1].first_clust = (dir_cluster == 0) ? ROOT_CLUSTER : dir_cluster;

    write_cluster(new_dir_clust, clust_buf);
    return 0;
}

uint16_t fs_cd(uint16_t current_cluster, const char *dirname, char *current_path, uint32_t path_max) {
    if (fat_strcmp(dirname, "/") == 0) {
        if (path_max >= 2) {
            current_path[0] = '/';
            current_path[1] = '\0';
        }
        return ROOT_CLUSTER;
    }

    dir_slot_t slot;
    if (find_dir_slot(current_cluster, dirname, &slot) != 0 || !(slot.entry.attr & ATTR_DIRECTORY)) {
        return current_cluster;
    }

    uint16_t target_clust = slot.entry.first_clust;
    if (target_clust == 0) target_clust = ROOT_CLUSTER;

    if (fat_strcmp(dirname, "..") == 0) {
        int len = (int)fat_strlen(current_path);
        if (len > 1 && current_path[len - 1] == '/') current_path[--len] = '\0';
        while (len > 1 && current_path[len - 1] != '/') len--;
        current_path[len] = '\0';
    } else if (fat_strcmp(dirname, ".") != 0) {
        uint32_t cur_len = fat_strlen(current_path);
        uint32_t add_len = fat_strlen(dirname);
        if (cur_len + add_len + 2 < path_max) {
            fat_strcat(current_path, dirname);
            fat_strcat(current_path, "/");
        }
    }

    return target_clust;
}