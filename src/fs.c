/*
 * fs.c  —  Core Virtual File System Logic
 *
 * Implements:
 *   - mkfs (format), fs_load (mount)
 *   - Superblock, inode, bitmap helpers
 *   - Directory operations: mkdir, ls, cd
 *   - File operations:      create, write, read, rm, stat
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "fs.h"

/* ── Global runtime state ───────────────────────────────────────────────── */
uint16_t cwd_inode = 0;
char     cwd_path[512] = "/";

/* ════════════════════════════════════════════════════════════════════════════
 *  LOW-LEVEL HELPERS
 * ══════════════════════════════════════════════════════════════════════════ */

int sb_read(Superblock *sb)
{
    return disk_read_block(SUPERBLOCK_NUM, sb);
}

int sb_write(Superblock *sb)
{
    return disk_write_block(SUPERBLOCK_NUM, sb);
}

/* Each inode is BLOCK_SIZE/INODE_COUNT bytes → packed into inode table blocks */
int inode_read(uint16_t num, Inode *inode)
{
    if (num >= INODE_COUNT) return -1;

    uint8_t buf[BLOCK_SIZE];
    /* How many inodes fit in one block? */
    int per_block = BLOCK_SIZE / sizeof(Inode);
    uint32_t block = INODE_TABLE_START + (num / per_block);
    int      index = num % per_block;

    if (disk_read_block(block, buf) < 0) return -1;
    memcpy(inode, buf + index * sizeof(Inode), sizeof(Inode));
    return 0;
}

int inode_write(uint16_t num, const Inode *inode)
{
    if (num >= INODE_COUNT) return -1;

    uint8_t buf[BLOCK_SIZE];
    int per_block = BLOCK_SIZE / sizeof(Inode);
    uint32_t block = INODE_TABLE_START + (num / per_block);
    int      index = num % per_block;

    if (disk_read_block(block, buf) < 0) return -1;
    memcpy(buf + index * sizeof(Inode), inode, sizeof(Inode));
    return disk_write_block(block, buf);
}

int bitmap_read(uint8_t *bmap)
{
    return disk_read_block(BITMAP_BLOCK, bmap);
}

int bitmap_write(uint8_t *bmap)
{
    return disk_write_block(BITMAP_BLOCK, bmap);
}

/* ── Inode allocator ────────────────────────────────────────────────────── */
uint16_t inode_alloc(void)
{
    for (uint16_t i = 0; i < INODE_COUNT; i++) {
        Inode in;
        if (inode_read(i, &in) < 0) continue;
        if (in.type == FT_FREE) {
            /* caller must fill in the inode and write it back */
            return i;
        }
    }
    return (uint16_t)-1;   /* no free inode */
}

void inode_free(uint16_t num)
{
    Inode in;
    memset(&in, 0, sizeof(Inode));
    in.type = FT_FREE;
    inode_write(num, &in);

    Superblock sb;
    sb_read(&sb);
    sb.free_inodes++;
    sb_write(&sb);
}

/* ── Block allocator (uses bitmap, blocks DATA_START…TOTAL_BLOCKS-1) ────── */
uint32_t block_alloc(void)
{
    uint8_t bmap[BLOCK_SIZE];
    bitmap_read(bmap);

    for (uint32_t b = DATA_START; b < TOTAL_BLOCKS; b++) {
        uint32_t byte = b / 8;
        uint32_t bit  = b % 8;
        if (byte >= BLOCK_SIZE) break;
        if (!(bmap[byte] & (1 << bit))) {
            bmap[byte] |= (1 << bit);
            bitmap_write(bmap);

            /* zero out the newly allocated block */
            uint8_t zero[BLOCK_SIZE];
            memset(zero, 0, BLOCK_SIZE);
            disk_write_block(b, zero);

            Superblock sb;
            sb_read(&sb);
            sb.free_blocks--;
            sb_write(&sb);

            return b;
        }
    }
    return 0;   /* 0 is superblock — signals "no free block" */
}

void block_free(uint32_t num)
{
    if (num < DATA_START || num >= TOTAL_BLOCKS) return;
    uint8_t bmap[BLOCK_SIZE];
    bitmap_read(bmap);
    bmap[num / 8] &= ~(1 << (num % 8));
    bitmap_write(bmap);

    Superblock sb;
    sb_read(&sb);
    sb.free_blocks++;
    sb_write(&sb);
}

/* ════════════════════════════════════════════════════════════════════════════
 *  FORMAT & MOUNT
 * ══════════════════════════════════════════════════════════════════════════ */

int fs_mkfs(void)
{
    /* Create / overwrite the disk image */
    FILE *f = fopen(DISK_FILE, "wb");
    if (!f) { perror("mkfs: cannot create disk"); return -1; }

    uint8_t zero[BLOCK_SIZE];
    memset(zero, 0, BLOCK_SIZE);
    for (int i = 0; i < TOTAL_BLOCKS; i++) fwrite(zero, BLOCK_SIZE, 1, f);
    fclose(f);

    if (disk_open() < 0) { perror("mkfs: disk_open"); return -1; }

    /* --- Superblock --- */
    Superblock sb;
    memset(&sb, 0, sizeof(sb));
    sb.magic        = VFS_MAGIC;
    sb.total_blocks = TOTAL_BLOCKS;
    sb.free_blocks  = TOTAL_BLOCKS - DATA_START;
    sb.inode_count  = INODE_COUNT;
    sb.free_inodes  = INODE_COUNT - 1;   /* root inode allocated below */
    sb.root_inode   = 0;
    sb_write(&sb);

    /* --- Root inode (inode 0, directory "/") --- */
    Inode root;
    memset(&root, 0, sizeof(root));
    root.type     = FT_DIR;
    root.created  = (uint32_t)time(NULL);
    root.modified = root.created;

    /* Allocate one block for root directory entries */
    uint32_t root_block = block_alloc();
    root.direct[0]  = root_block;
    root.blocks_used = 1;
    inode_write(0, &root);

    /* Write empty directory block (no "." or ".." for simplicity) */
    uint8_t dir_buf[BLOCK_SIZE];
    memset(dir_buf, 0, BLOCK_SIZE);
    disk_write_block(root_block, dir_buf);

    printf("mkfs: Disk formatted. %u blocks, %u inodes.\n",
           TOTAL_BLOCKS, INODE_COUNT);

    cwd_inode = 0;
    snprintf(cwd_path, sizeof(cwd_path), "/");
    return 0;
}

int fs_load(void)
{
    if (disk_open() < 0) return -1;

    Superblock sb;
    if (sb_read(&sb) < 0 || sb.magic != VFS_MAGIC) {
        disk_close();
        return -1;
    }

    cwd_inode = (uint16_t)sb.root_inode;
    snprintf(cwd_path, sizeof(cwd_path), "/");
    return 0;
}

/* ════════════════════════════════════════════════════════════════════════════
 *  DIRECTORY HELPERS
 * ══════════════════════════════════════════════════════════════════════════ */

/*
 * Scan all data blocks of dir_inode looking for an entry named 'name'.
 * Returns 0 on found, -1 on not found.
 */
int dir_find(uint16_t dir_inode, const char *name,
             uint16_t *out_inum, uint8_t *out_type)
{
    Inode dir;
    if (inode_read(dir_inode, &dir) < 0 || dir.type != FT_DIR) return -1;

    int per_block = BLOCK_SIZE / sizeof(DirEntry);

    for (int b = 0; b < DIRECT_BLOCKS; b++) {
        if (dir.direct[b] == 0) continue;
        uint8_t buf[BLOCK_SIZE];
        disk_read_block(dir.direct[b], buf);
        DirEntry *entries = (DirEntry *)buf;
        for (int i = 0; i < per_block; i++) {
            if (entries[i].inode_num == 0 && entries[i].name[0] == '\0') continue;
            if (strncmp(entries[i].name, name, MAX_FILENAME) == 0) {
                if (out_inum) *out_inum = entries[i].inode_num;
                if (out_type) *out_type = entries[i].type;
                return 0;
            }
        }
    }
    return -1;
}

/*
 * Add a directory entry (name → child_inum, type) to dir_inode.
 */
int dir_add(uint16_t dir_inode, const char *name,
            uint16_t child_inum, uint8_t type)
{
    Inode dir;
    if (inode_read(dir_inode, &dir) < 0) return -1;

    int per_block = BLOCK_SIZE / sizeof(DirEntry);

    /* Search existing blocks for a free slot */
    for (int b = 0; b < DIRECT_BLOCKS; b++) {
        if (dir.direct[b] == 0) continue;
        uint8_t buf[BLOCK_SIZE];
        disk_read_block(dir.direct[b], buf);
        DirEntry *entries = (DirEntry *)buf;
        for (int i = 0; i < per_block; i++) {
            if (entries[i].inode_num == 0 && entries[i].name[0] == '\0') {
                entries[i].inode_num = child_inum;
                entries[i].type      = type;
                strncpy(entries[i].name, name, MAX_FILENAME - 1);
                entries[i].name[MAX_FILENAME - 1] = '\0';
                disk_write_block(dir.direct[b], buf);
                /* update dir modified time */
                dir.modified = (uint32_t)time(NULL);
                inode_write(dir_inode, &dir);
                return 0;
            }
        }
    }

    /* Need a new block for this directory */
    for (int b = 0; b < DIRECT_BLOCKS; b++) {
        if (dir.direct[b] == 0) {
            uint32_t nb = block_alloc();
            if (nb == 0) { fprintf(stderr, "fs: disk full.\n"); return -1; }
            dir.direct[b]  = nb;
            dir.blocks_used++;
            dir.modified = (uint32_t)time(NULL);
            inode_write(dir_inode, &dir);

            uint8_t buf[BLOCK_SIZE];
            memset(buf, 0, BLOCK_SIZE);
            DirEntry *entries = (DirEntry *)buf;
            entries[0].inode_num = child_inum;
            entries[0].type      = type;
            strncpy(entries[0].name, name, MAX_FILENAME - 1);
            entries[0].name[MAX_FILENAME - 1] = '\0';
            disk_write_block(nb, buf);
            return 0;
        }
    }

    fprintf(stderr, "fs: directory full (max %d entries).\n",
            DIRECT_BLOCKS * per_block);
    return -1;
}

/*
 * Remove a directory entry by name from dir_inode.
 */
int dir_remove(uint16_t dir_inode, const char *name)
{
    Inode dir;
    if (inode_read(dir_inode, &dir) < 0) return -1;

    int per_block = BLOCK_SIZE / sizeof(DirEntry);

    for (int b = 0; b < DIRECT_BLOCKS; b++) {
        if (dir.direct[b] == 0) continue;
        uint8_t buf[BLOCK_SIZE];
        disk_read_block(dir.direct[b], buf);
        DirEntry *entries = (DirEntry *)buf;
        for (int i = 0; i < per_block; i++) {
            if (strncmp(entries[i].name, name, MAX_FILENAME) == 0) {
                memset(&entries[i], 0, sizeof(DirEntry));
                disk_write_block(dir.direct[b], buf);
                dir.modified = (uint32_t)time(NULL);
                inode_write(dir_inode, &dir);
                return 0;
            }
        }
    }
    return -1;
}

/* ════════════════════════════════════════════════════════════════════════════
 *  DIRECTORY COMMANDS
 * ══════════════════════════════════════════════════════════════════════════ */

int fs_mkdir(const char *name)
{
    if (strlen(name) == 0 || strlen(name) >= MAX_FILENAME) {
        fprintf(stderr, "mkdir: invalid name.\n"); return -1;
    }
    uint16_t dummy;
    if (dir_find(cwd_inode, name, &dummy, NULL) == 0) {
        fprintf(stderr, "mkdir: '%s' already exists.\n", name); return -1;
    }

    Superblock sb; sb_read(&sb);
    if (sb.free_inodes == 0) { fprintf(stderr, "mkdir: no free inodes.\n"); return -1; }

    uint16_t inum = inode_alloc();
    if (inum == (uint16_t)-1) { fprintf(stderr, "mkdir: inode alloc failed.\n"); return -1; }

    uint32_t dblock = block_alloc();
    if (dblock == 0) { fprintf(stderr, "mkdir: disk full.\n"); return -1; }

    /* Initialise the new directory inode */
    Inode newdir;
    memset(&newdir, 0, sizeof(newdir));
    newdir.type        = FT_DIR;
    newdir.direct[0]   = dblock;
    newdir.blocks_used = 1;
    newdir.created     = (uint32_t)time(NULL);
    newdir.modified    = newdir.created;
    inode_write(inum, &newdir);

    /* Empty block for directory entries */
    uint8_t buf[BLOCK_SIZE];
    memset(buf, 0, BLOCK_SIZE);
    disk_write_block(dblock, buf);

    /* Update superblock */
    sb.free_inodes--;
    sb_write(&sb);

    /* Add entry to current directory */
    if (dir_add(cwd_inode, name, inum, FT_DIR) < 0) return -1;

    printf("mkdir: created directory '%s'\n", name);
    return 0;
}

int fs_ls(void)
{
    Inode dir;
    if (inode_read(cwd_inode, &dir) < 0 || dir.type != FT_DIR) {
        fprintf(stderr, "ls: cannot read current directory.\n"); return -1;
    }

    int per_block = BLOCK_SIZE / sizeof(DirEntry);
    int count = 0;

    printf("\nDirectory listing: %s\n", cwd_path);
    printf("%-6s  %-4s  %-28s  %s\n", "Inode", "Type", "Name", "Size");
    printf("%-6s  %-4s  %-28s  %s\n", "------", "----",
           "----------------------------", "----");

    for (int b = 0; b < DIRECT_BLOCKS; b++) {
        if (dir.direct[b] == 0) continue;
        uint8_t buf[BLOCK_SIZE];
        disk_read_block(dir.direct[b], buf);
        DirEntry *entries = (DirEntry *)buf;
        for (int i = 0; i < per_block; i++) {
            if (entries[i].name[0] == '\0') continue;
            Inode child;
            inode_read(entries[i].inode_num, &child);
            const char *tstr = (entries[i].type == FT_DIR) ? "DIR " : "FILE";
            printf("%-6u  %-4s  %-28s  %u bytes\n",
                   entries[i].inode_num, tstr,
                   entries[i].name, child.size);
            count++;
        }
    }

    if (count == 0) printf("  (empty directory)\n");
    printf("\n%d item(s)\n\n", count);
    return 0;
}

int fs_cd(const char *name)
{
    if (strcmp(name, "/") == 0) {
        cwd_inode = 0;
        snprintf(cwd_path, sizeof(cwd_path), "/");
        return 0;
    }
    if (strcmp(name, "..") == 0) {
        /* Simple back: go to root (full parent tracking is complex) */
        cwd_inode = 0;
        snprintf(cwd_path, sizeof(cwd_path), "/");
        printf("cd: moved to /\n");
        return 0;
    }

    uint16_t inum; uint8_t type;
    if (dir_find(cwd_inode, name, &inum, &type) < 0) {
        fprintf(stderr, "cd: '%s' not found.\n", name); return -1;
    }
    if (type != FT_DIR) {
        fprintf(stderr, "cd: '%s' is not a directory.\n", name); return -1;
    }

    cwd_inode = inum;
    /* Update display path */
    if (strcmp(cwd_path, "/") == 0)
        snprintf(cwd_path, sizeof(cwd_path), "/%s", name);
    else {
        char tmp[512];
        snprintf(tmp, sizeof(tmp), "%s/%s", cwd_path, name);
        strncpy(cwd_path, tmp, sizeof(cwd_path) - 1);
    }
    return 0;
}

/* ════════════════════════════════════════════════════════════════════════════
 *  FILE COMMANDS
 * ══════════════════════════════════════════════════════════════════════════ */

int fs_create(const char *name)
{
    if (strlen(name) == 0 || strlen(name) >= MAX_FILENAME) {
        fprintf(stderr, "create: invalid filename.\n"); return -1;
    }
    uint16_t dummy;
    if (dir_find(cwd_inode, name, &dummy, NULL) == 0) {
        fprintf(stderr, "create: '%s' already exists.\n", name); return -1;
    }

    Superblock sb; sb_read(&sb);
    if (sb.free_inodes == 0) { fprintf(stderr, "create: no free inodes.\n"); return -1; }

    uint16_t inum = inode_alloc();
    if (inum == (uint16_t)-1) return -1;

    Inode newfile;
    memset(&newfile, 0, sizeof(newfile));
    newfile.type     = FT_FILE;
    newfile.size     = 0;
    newfile.created  = (uint32_t)time(NULL);
    newfile.modified = newfile.created;
    inode_write(inum, &newfile);

    sb.free_inodes--;
    sb_write(&sb);

    dir_add(cwd_inode, name, inum, FT_FILE);
    printf("create: file '%s' created (inode %u).\n", name, inum);
    return 0;
}

int fs_write(const char *name, const char *data)
{
    uint16_t inum; uint8_t type;
    if (dir_find(cwd_inode, name, &inum, &type) < 0) {
        fprintf(stderr, "write: '%s' not found.\n", name); return -1;
    }
    if (type != FT_FILE) { fprintf(stderr, "write: '%s' is a directory.\n", name); return -1; }

    Inode file;
    inode_read(inum, &file);

    /* Free existing blocks first (overwrite semantics) */
    for (int b = 0; b < DIRECT_BLOCKS; b++) {
        if (file.direct[b]) {
            block_free(file.direct[b]);
            file.direct[b] = 0;
        }
    }
    file.blocks_used = 0;
    file.size        = 0;

    uint32_t len       = (uint32_t)strlen(data);
    uint32_t remaining = len;
    uint32_t offset    = 0;
    int      block_idx = 0;

    while (remaining > 0 && block_idx < DIRECT_BLOCKS) {
        uint32_t nb = block_alloc();
        if (nb == 0) { fprintf(stderr, "write: disk full.\n"); break; }

        uint8_t buf[BLOCK_SIZE];
        memset(buf, 0, BLOCK_SIZE);
        uint32_t chunk = (remaining < BLOCK_SIZE) ? remaining : BLOCK_SIZE;
        memcpy(buf, data + offset, chunk);
        disk_write_block(nb, buf);

        file.direct[block_idx++] = nb;
        file.blocks_used++;
        offset    += chunk;
        remaining -= chunk;
    }

    file.size     = len - remaining;   /* bytes actually written */
    file.modified = (uint32_t)time(NULL);
    inode_write(inum, &file);

    printf("write: %u bytes written to '%s'.\n", file.size, name);
    return 0;
}

int fs_read(const char *name)
{
    uint16_t inum; uint8_t type;
    if (dir_find(cwd_inode, name, &inum, &type) < 0) {
        fprintf(stderr, "read: '%s' not found.\n", name); return -1;
    }
    if (type != FT_FILE) { fprintf(stderr, "read: '%s' is a directory.\n", name); return -1; }

    Inode file;
    inode_read(inum, &file);

    if (file.size == 0) { printf("(empty file)\n"); return 0; }

    printf("\n--- Contents of '%s' ---\n", name);
    uint32_t remaining = file.size;
    for (int b = 0; b < DIRECT_BLOCKS && remaining > 0; b++) {
        if (file.direct[b] == 0) continue;
        uint8_t buf[BLOCK_SIZE];
        disk_read_block(file.direct[b], buf);
        uint32_t chunk = (remaining < BLOCK_SIZE) ? remaining : BLOCK_SIZE;
        fwrite(buf, 1, chunk, stdout);
        remaining -= chunk;
    }
    printf("\n--- EOF ---\n\n");
    return 0;
}

int fs_rm(const char *name)
{
    uint16_t inum; uint8_t type;
    if (dir_find(cwd_inode, name, &inum, &type) < 0) {
        fprintf(stderr, "rm: '%s' not found.\n", name); return -1;
    }
    if (type == FT_DIR) {
        fprintf(stderr, "rm: '%s' is a directory. Use rmdir (not implemented).\n", name);
        return -1;
    }

    Inode file;
    inode_read(inum, &file);

    /* Free all data blocks */
    for (int b = 0; b < DIRECT_BLOCKS; b++) {
        if (file.direct[b]) block_free(file.direct[b]);
    }

    /* Free inode */
    inode_free(inum);

    /* Remove directory entry */
    dir_remove(cwd_inode, name);

    printf("rm: '%s' removed.\n", name);
    return 0;
}

int fs_stat(const char *name)
{
    uint16_t inum; uint8_t type;
    if (dir_find(cwd_inode, name, &inum, &type) < 0) {
        fprintf(stderr, "stat: '%s' not found.\n", name); return -1;
    }

    Inode file;
    inode_read(inum, &file);

    time_t ts_created  = (time_t)file.created;
    time_t ts_modified = (time_t)file.modified;
    char   buf_c[64], buf_m[64];
    strncpy(buf_c, ctime(&ts_created),  sizeof(buf_c)-1);  buf_c[sizeof(buf_c)-1]='\0';
    strncpy(buf_m, ctime(&ts_modified), sizeof(buf_m)-1);  buf_m[sizeof(buf_m)-1]='\0';

    printf("\n--- stat: %s ---\n", name);
    printf("  Inode       : %u\n",   inum);
    printf("  Type        : %s\n",   (file.type == FT_DIR) ? "Directory" : "File");
    printf("  Size        : %u bytes\n", file.size);
    printf("  Blocks used : %u\n",   file.blocks_used);
    printf("  Created     : %s",     buf_c);
    printf("  Modified    : %s",     buf_m);
    printf("  Block ptrs  : ");
    for (int b = 0; b < DIRECT_BLOCKS; b++) {
        if (file.direct[b]) printf("%u ", file.direct[b]);
    }
    printf("\n\n");
    return 0;
}
