# Simple Virtual File System (VFS)
## OS Lab Final Project — SZABIST Gharo

---

## Overview

A fully functional **user-space virtual file system** implemented in C.  
The file system lives inside a binary disk image (`vdisk.img`) and is
controlled through an interactive CLI shell — like a mini operating system
running inside your terminal on Ubuntu.

**Environment:** Oracle VirtualBox → Ubuntu 22.04 LTS

---

## Project Structure

```
vfs_project/
├── Makefile
├── README.md
├── include/
│   └── fs.h          ← All structs, constants, and function prototypes
└── src/
    ├── main.c        ← Entry point
    ├── disk.c        ← Virtual disk I/O (read/write blocks to vdisk.img)
    ├── fs.c          ← Core file system logic
    └── shell.c       ← Interactive CLI shell
```

---

## On-Disk Layout

```
vdisk.img  (1 MB = 2048 blocks × 512 bytes)
┌─────────────────────────────────┐
│  Block 0   │  Superblock        │  magic, total/free blocks, inode count
│  Block 1   │  Block Bitmap      │  1 bit per block (0=free, 1=used)
│  Block 2–9 │  Inode Table       │  64 inodes, each storing file metadata
│  Block 10+ │  Data Blocks       │  actual file and directory content
└─────────────────────────────────┘
```

### Key Structures

| Structure   | Fields                                                           |
|-------------|------------------------------------------------------------------|
| Superblock  | magic, total_blocks, free_blocks, inode_count, root_inode        |
| Inode       | type, size, blocks_used, direct[8], created, modified            |
| DirEntry    | inode_num, type, name[28]                                        |

---

## Build Instructions (Ubuntu)

### 1. Install required tools
```bash
sudo apt update
sudo apt install gcc make valgrind gdb -y
```

### 2. Clone / copy the project
```bash
cd ~
# if using git:
# git clone <your-repo-url>
cd vfs_project
```

### 3. Build
```bash
make
```

### 4. Run
```bash
./vfs
```

---

## Shell Commands

| Command                   | Description                                      |
|---------------------------|--------------------------------------------------|
| `mkfs`                    | Format the virtual disk (creates `vdisk.img`)    |
| `ls`                      | List contents of current directory               |
| `mkdir <name>`            | Create a new directory                           |
| `cd <name>`               | Change into a directory                          |
| `cd ..`                   | Go back to root (parent navigation)              |
| `create <filename>`       | Create a new empty file                          |
| `write <filename> <text>` | Write text to a file (overwrites existing)       |
| `read <filename>`         | Display a file's contents                        |
| `rm <filename>`           | Delete a file and free its blocks                |
| `stat <name>`             | Show inode metadata for a file or directory      |
| `df`                      | Display disk usage statistics                    |
| `help`                    | Show all commands                                |
| `exit` / `quit`           | Exit the shell                                   |

---

## Example Session

```
vfs:/$ mkfs
  WARNING: This will erase all data. Confirm? (yes/no): yes
  mkfs: Disk formatted. 2048 blocks, 64 inodes.

vfs:/$ mkdir documents
  mkdir: created directory 'documents'

vfs:/$ cd documents
vfs:/documents$ create notes.txt
  create: file 'notes.txt' created (inode 1).

vfs:/documents$ write notes.txt "Hello from VFS! This is my OS Lab project."
  write: 43 bytes written to 'notes.txt'.

vfs:/documents$ read notes.txt
  --- Contents of 'notes.txt' ---
  Hello from VFS! This is my OS Lab project.
  --- EOF ---

vfs:/documents$ stat notes.txt
  --- stat: notes.txt ---
    Inode       : 1
    Type        : File
    Size        : 43 bytes
    Blocks used : 1
    Created     : Wed May 20 14:00:00 2026
    Modified    : Wed May 20 14:00:01 2026
    Block ptrs  : 11

vfs:/documents$ ls
  Directory listing: /documents
  Inode   Type  Name                          Size
  ------  ----  ----------------------------  ----
  1       FILE  notes.txt                     43 bytes

  1 item(s)

vfs:/documents$ df
  === Disk Usage ===
    Total blocks : 2048  (1024 KB)
    Used  blocks : 13    (6 KB)
    Free  blocks : 2035  (1017 KB)
    Usage        : 0%
    Inodes total : 64
    Inodes used  : 2
    Inodes free  : 62

vfs:/documents$ rm notes.txt
  rm: 'notes.txt' removed.

vfs:/documents$ exit
  Goodbye!
```

---

## Testing with Valgrind

```bash
make valgrind
```

Expected output should show **0 errors, 0 leaks** after all operations.

---

## Testing with GDB (Debug Build)

```bash
make debug
gdb ./vfs_debug
(gdb) break fs_write
(gdb) run
```

---

## Design Decisions

- **User-space only** — no kernel modules required, completely safe on shared systems
- **Binary image file** — the entire "disk" is `vdisk.img`, sandboxed from the host
- **Inode-based** — mirrors real Unix file systems (ext2/ext4 architecture)
- **Bitmap allocator** — O(1) block lookup, prevents double-allocation
- **Overwrite semantics on write** — simpler and safer for lab scope
- **No dynamic memory** — all buffers are stack-allocated, minimising memory leaks

---

## Limitations (known scope boundaries)

- Maximum 64 files/directories total
- Maximum file size: 8 blocks × 512 bytes = 4096 bytes
- No symbolic links or hard links
- `cd ..` returns to root (full parent-tracking adds complexity beyond scope)
- No file permissions or user model

---

## Authors

| Name | Registration ID |
|------|----------------|
| [Student 1] | [Reg ID] |
| [Student 2] | [Reg ID] |
| [Student 3] | [Reg ID] |

**Instructor:** Mansoor Ahmed  
**Course:** Operating Systems Lab — SZABIST Gharo  
**Submission:** June 4, 2026
