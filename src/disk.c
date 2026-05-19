/*
 * disk.c  —  Virtual Disk I/O Layer
 *
 * All reads and writes to the virtual disk image go through here.
 * The disk is a flat binary file (vdisk.img) divided into fixed-size blocks.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fs.h"

static FILE *disk_fp = NULL;

/* ── Open the disk image (must already exist) ───────────────────────────── */
int disk_open(void)
{
    disk_fp = fopen(DISK_FILE, "r+b");
    if (!disk_fp) {
        return -1;   /* caller handles: file may not exist yet */
    }
    return 0;
}

/* ── Close the disk image ───────────────────────────────────────────────── */
void disk_close(void)
{
    if (disk_fp) {
        fclose(disk_fp);
        disk_fp = NULL;
    }
}

/* ── Read one block from the disk ───────────────────────────────────────── */
int disk_read_block(uint32_t block_num, void *buf)
{
    if (!disk_fp) {
        fprintf(stderr, "[disk] Error: disk not open.\n");
        return -1;
    }
    if (block_num >= TOTAL_BLOCKS) {
        fprintf(stderr, "[disk] Error: block %u out of range.\n", block_num);
        return -1;
    }

    long offset = (long)block_num * BLOCK_SIZE;
    if (fseek(disk_fp, offset, SEEK_SET) != 0) {
        fprintf(stderr, "[disk] fseek failed for block %u.\n", block_num);
        return -1;
    }
    if (fread(buf, BLOCK_SIZE, 1, disk_fp) != 1) {
        fprintf(stderr, "[disk] fread failed for block %u.\n", block_num);
        return -1;
    }
    return 0;
}

/* ── Write one block to the disk ────────────────────────────────────────── */
int disk_write_block(uint32_t block_num, const void *buf)
{
    if (!disk_fp) {
        fprintf(stderr, "[disk] Error: disk not open.\n");
        return -1;
    }
    if (block_num >= TOTAL_BLOCKS) {
        fprintf(stderr, "[disk] Error: block %u out of range.\n", block_num);
        return -1;
    }

    long offset = (long)block_num * BLOCK_SIZE;
    if (fseek(disk_fp, offset, SEEK_SET) != 0) {
        fprintf(stderr, "[disk] fseek failed for block %u.\n", block_num);
        return -1;
    }
    if (fwrite(buf, BLOCK_SIZE, 1, disk_fp) != 1) {
        fprintf(stderr, "[disk] fwrite failed for block %u.\n", block_num);
        return -1;
    }
    fflush(disk_fp);
    return 0;
}
