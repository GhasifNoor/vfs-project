/*
 * shell.c  —  Interactive VFS Shell
 *
 * Parses user commands and dispatches to the filesystem API.
 * Supports: mkfs, ls, mkdir, cd, create, write, read, rm, stat,
 *           df, help, exit
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "fs.h"

#define MAX_INPUT   1024
#define MAX_ARGS    32

/* ── Strip leading/trailing whitespace in-place ─────────────────────────── */
static char *trim(char *s)
{
    while (isspace((unsigned char)*s)) s++;
    if (*s == '\0') return s;
    char *end = s + strlen(s) - 1;
    while (end > s && isspace((unsigned char)*end)) end--;
    *(end + 1) = '\0';
    return s;
}

/* ── Split input into argc/argv (respects quoted strings) ───────────────── */
static int parse_args(char *line, char *argv[], int max_args)
{
    int argc = 0;
    char *p  = line;

    while (*p && argc < max_args - 1) {
        /* skip spaces */
        while (isspace((unsigned char)*p)) p++;
        if (*p == '\0') break;

        if (*p == '"') {
            /* quoted argument */
            p++;
            argv[argc++] = p;
            while (*p && *p != '"') p++;
            if (*p == '"') { *p = '\0'; p++; }
        } else {
            argv[argc++] = p;
            while (*p && !isspace((unsigned char)*p)) p++;
            if (*p) { *p = '\0'; p++; }
        }
    }
    argv[argc] = NULL;
    return argc;
}

/* ── df: show disk usage ────────────────────────────────────────────────── */
static void cmd_df(void)
{
    Superblock sb;
    if (sb_read(&sb) < 0) { fprintf(stderr, "df: cannot read superblock.\n"); return; }

    uint32_t used_blocks = sb.total_blocks - sb.free_blocks;
    uint32_t used_pct    = (used_blocks * 100) / sb.total_blocks;
    uint32_t used_inodes = sb.inode_count - sb.free_inodes;

    printf("\n=== Disk Usage ===\n");
    printf("  Total blocks : %u  (%u KB)\n",
           sb.total_blocks, sb.total_blocks * BLOCK_SIZE / 1024);
    printf("  Used  blocks : %u  (%u KB)\n",
           used_blocks, used_blocks * BLOCK_SIZE / 1024);
    printf("  Free  blocks : %u  (%u KB)\n",
           sb.free_blocks, sb.free_blocks * BLOCK_SIZE / 1024);
    printf("  Usage        : %u%%\n", used_pct);
    printf("  Inodes total : %u\n", sb.inode_count);
    printf("  Inodes used  : %u\n", used_inodes);
    printf("  Inodes free  : %u\n", sb.free_inodes);
    printf("\n");
}

/* ── help ────────────────────────────────────────────────────────────────── */
static void cmd_help(void)
{
    printf("\n╔══════════════════════════════════════════════════════╗\n");
    printf("║          Simple Virtual File System — Commands       ║\n");
    printf("╠══════════════════════════════════════════════════════╣\n");
    printf("║  mkfs                 Format the virtual disk        ║\n");
    printf("║  ls                   List current directory         ║\n");
    printf("║  mkdir <name>         Create a directory             ║\n");
    printf("║  cd <name|...|/>      Change directory               ║\n");
    printf("║  create <name>        Create an empty file           ║\n");
    printf("║  write <name> <text>  Write text to a file           ║\n");
    printf("║  read  <name>         Read and display a file        ║\n");
    printf("║  rm    <name>         Delete a file                  ║\n");
    printf("║  stat  <name>         Show inode info for file/dir   ║\n");
    printf("║  df                   Show disk usage statistics      ║\n");
    printf("║  help                 Show this help message          ║\n");
    printf("║  exit / quit          Exit the shell                  ║\n");
    printf("╚══════════════════════════════════════════════════════╝\n\n");
}

/* ── Main shell loop ─────────────────────────────────────────────────────── */
void shell_run(void)
{
    char   input[MAX_INPUT];
    char  *argv[MAX_ARGS];
    int    argc;

    printf("\n");
    printf("╔══════════════════════════════════════════════════════╗\n");
    printf("║    Simple Virtual File System — OS Lab Project       ║\n");
    printf("║    SZABIST Gharo  |  Type 'help' to get started      ║\n");
    printf("╚══════════════════════════════════════════════════════╝\n\n");

    /* Try to load existing disk; if not found, prompt mkfs */
    if (fs_load() < 0) {
        printf("No valid disk found. Run 'mkfs' to format a new disk.\n\n");
    } else {
        Superblock sb; sb_read(&sb);
        printf("Disk loaded: %u blocks, %u inodes, %u free blocks.\n\n",
               sb.total_blocks, sb.inode_count, sb.free_blocks);
    }

    while (1) {
        /* Print prompt */
        printf("vfs:%s$ ", cwd_path);
        fflush(stdout);

        if (!fgets(input, sizeof(input), stdin)) {
            printf("\n");
            break;
        }

        char *line = trim(input);
        if (strlen(line) == 0) continue;

        /* Make a copy for parsing (parse_args modifies the string) */
        char line_copy[MAX_INPUT];
        strncpy(line_copy, line, sizeof(line_copy) - 1);
        line_copy[sizeof(line_copy) - 1] = '\0';

        argc = parse_args(line_copy, argv, MAX_ARGS);
        if (argc == 0) continue;

        const char *cmd = argv[0];

        /* ── Dispatch ─────────────────────────────────────────────── */

        if (strcmp(cmd, "exit") == 0 || strcmp(cmd, "quit") == 0) {
            printf("Goodbye!\n");
            disk_close();
            break;
        }
        else if (strcmp(cmd, "help") == 0) {
            cmd_help();
        }
        else if (strcmp(cmd, "mkfs") == 0) {
            /* Warn if disk already exists */
            printf("WARNING: This will erase all data. Confirm? (yes/no): ");
            fflush(stdout);
            char confirm[16];
            if (fgets(confirm, sizeof(confirm), stdin)) {
                if (strncmp(trim(confirm), "yes", 3) == 0) {
                    disk_close();
                    fs_mkfs();
                } else {
                    printf("mkfs cancelled.\n");
                }
            }
        }
        else if (strcmp(cmd, "ls") == 0) {
            fs_ls();
        }
        else if (strcmp(cmd, "mkdir") == 0) {
            if (argc < 2) {
                fprintf(stderr, "Usage: mkdir <name>\n");
            } else {
                fs_mkdir(argv[1]);
            }
        }
        else if (strcmp(cmd, "cd") == 0) {
            if (argc < 2) {
                fprintf(stderr, "Usage: cd <name | .. | />\n");
            } else {
                fs_cd(argv[1]);
            }
        }
        else if (strcmp(cmd, "create") == 0) {
            if (argc < 2) {
                fprintf(stderr, "Usage: create <filename>\n");
            } else {
                fs_create(argv[1]);
            }
        }
        else if (strcmp(cmd, "write") == 0) {
            if (argc < 3) {
                fprintf(stderr, "Usage: write <filename> \"<text>\"\n");
                fprintf(stderr, "  (wrap text in quotes for spaces)\n");
            } else {
                /*
                 * If argv[2..] are multiple words (user forgot quotes),
                 * rejoin them with spaces into one string.
                 */
                char data[BLOCK_SIZE * DIRECT_BLOCKS];
                memset(data, 0, sizeof(data));
                for (int i = 2; i < argc; i++) {
                    if (i > 2) strncat(data, " ", sizeof(data) - strlen(data) - 1);
                    strncat(data, argv[i], sizeof(data) - strlen(data) - 1);
                }
                fs_write(argv[1], data);
            }
        }
        else if (strcmp(cmd, "read") == 0) {
            if (argc < 2) {
                fprintf(stderr, "Usage: read <filename>\n");
            } else {
                fs_read(argv[1]);
            }
        }
        else if (strcmp(cmd, "rm") == 0) {
            if (argc < 2) {
                fprintf(stderr, "Usage: rm <filename>\n");
            } else {
                fs_rm(argv[1]);
            }
        }
        else if (strcmp(cmd, "stat") == 0) {
            if (argc < 2) {
                fprintf(stderr, "Usage: stat <name>\n");
            } else {
                fs_stat(argv[1]);
            }
        }
        else if (strcmp(cmd, "df") == 0) {
            cmd_df();
        }
        else {
            fprintf(stderr, "Unknown command: '%s'. Type 'help' for commands.\n", cmd);
        }
    }
}
