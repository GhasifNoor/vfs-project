#ifndef FS_H
#define FS_H

#include <stdint.h>
#include <time.h>

/* ─── Disk Layout Constants ─────────────────────────────────────────────── */
#define DISK_FILE        "vdisk.img"
#define BLOCK_SIZE       512          /* bytes per block                     */
#define TOTAL_BLOCKS     2048         /* 1 MB virtual disk                   */
#define INODE_COUNT      64           /* max files + dirs                    */
#define MAX_FILENAME     28           /* max chars in a filename             */
#define DIRECT_BLOCKS    8            /* data block pointers per inode       */
#define DIR_ENTRIES_MAX  16           /* directory entries per block         */

/* Block numbers for each region */
#define SUPERBLOCK_NUM   0
#define BITMAP_BLOCK     1
#define INODE_TABLE_START 2
#define INODE_TABLE_BLOCKS 8          /* blocks reserved for inode table     */
#define DATA_START       10           /* first usable data block             */

#define VFS_MAGIC        0xDEADC0DE   /* magic number to validate disk       */

/* ─── File Types ─────────────────────────────────────────────────────────── */
#define FT_FREE  0
#define FT_FILE  1
#define FT_DIR   2

/* ─── Superblock ─────────────────────────────────────────────────────────── */
typedef struct {
    uint32_t magic;
    uint32_t total_blocks;
    uint32_t free_blocks;
    uint32_t inode_count;
    uint32_t free_inodes;
    uint32_t root_inode;
    uint8_t  _pad[BLOCK_SIZE - 24];
} __attribute__((packed)) Superblock;

/* ─── Inode ──────────────────────────────────────────────────────────────── */
/* Each inode is exactly 64 bytes so 8 fit in one 512-byte block             */
#define INODE_SIZE 64
typedef struct {
    uint8_t  type;              /* FT_FREE / FT_FILE / FT_DIR               */
    uint8_t  _pad1[3];          /* alignment                                 */
    uint32_t size;              /* bytes written                             */
    uint32_t blocks_used;       /* number of data blocks allocated           */
    uint32_t direct[DIRECT_BLOCKS]; /* block numbers (0 = unused)           */
    uint32_t created;           /* unix timestamp                            */
    uint32_t modified;          /* unix timestamp                            */
    /* total so far: 1+3+4+4+(8*4)+4+4 = 52 bytes → pad to 64 */
    uint8_t  _pad2[12];
} __attribute__((packed)) Inode;

/* ─── Directory Entry ────────────────────────────────────────────────────── */
typedef struct {
    uint16_t inode_num;
    uint8_t  type;              /* FT_FILE or FT_DIR                        */
    uint8_t  _pad;
    char     name[MAX_FILENAME];
} __attribute__((packed)) DirEntry;

/* ─── Runtime State ──────────────────────────────────────────────────────── */
extern uint16_t cwd_inode;      /* current working directory inode number   */
extern char     cwd_path[512];  /* display path string                      */

/* ─── Disk API ───────────────────────────────────────────────────────────── */
int  disk_open(void);
void disk_close(void);
int  disk_read_block(uint32_t block_num, void *buf);
int  disk_write_block(uint32_t block_num, const void *buf);

/* ─── Filesystem API ─────────────────────────────────────────────────────── */
int  fs_mkfs(void);
int  fs_load(void);

int  fs_mkdir(const char *name);
int  fs_ls(void);
int  fs_cd(const char *name);

int  fs_create(const char *name);
int  fs_write(const char *name, const char *data);
int  fs_read(const char *name);
int  fs_rm(const char *name);
int  fs_stat(const char *name);

/* ─── Internal helpers (used across .c files) ────────────────────────────── */
int      sb_read(Superblock *sb);
int      sb_write(Superblock *sb);
int      inode_read(uint16_t num, Inode *inode);
int      inode_write(uint16_t num, const Inode *inode);
int      bitmap_read(uint8_t *bmap);   /* bmap must be BLOCK_SIZE bytes     */
int      bitmap_write(uint8_t *bmap);
uint16_t inode_alloc(void);
void     inode_free(uint16_t num);
uint32_t block_alloc(void);
void     block_free(uint32_t num);
int      dir_find(uint16_t dir_inode, const char *name, uint16_t *out_inum, uint8_t *out_type);
int      dir_add(uint16_t dir_inode, const char *name, uint16_t child_inum, uint8_t type);
int      dir_remove(uint16_t dir_inode, const char *name);

#endif /* FS_H */
