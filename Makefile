# ─── VFS Project Makefile ────────────────────────────────────────────────────
# Usage:
#   make          — build the vfs binary
#   make clean    — remove build artifacts
#   make run      — build and run the shell
#   make valgrind — run with Valgrind memory checker
#   make debug    — build with debug symbols for GDB

CC      = gcc
CFLAGS  = -Wall -Wextra -Wpedantic -std=c99 -Iinclude
DBGFLAGS = -g -O0
TARGET  = vfs
SRCDIR  = src
SOURCES = $(SRCDIR)/main.c \
          $(SRCDIR)/disk.c \
          $(SRCDIR)/fs.c   \
          $(SRCDIR)/shell.c

.PHONY: all clean run valgrind debug

all: $(TARGET)

$(TARGET): $(SOURCES)
	$(CC) $(CFLAGS) -o $(TARGET) $(SOURCES)
	@echo ""
	@echo "  Build successful! Run with: ./$(TARGET)"
	@echo ""

debug: $(SOURCES)
	$(CC) $(CFLAGS) $(DBGFLAGS) -o $(TARGET)_debug $(SOURCES)
	@echo "  Debug build ready: ./$(TARGET)_debug"

run: all
	./$(TARGET)

valgrind: all
	valgrind --leak-check=full \
	         --show-leak-kinds=all \
	         --track-origins=yes \
	         --verbose \
	         ./$(TARGET)

clean:
	rm -f $(TARGET) $(TARGET)_debug vdisk.img
	@echo "  Cleaned build artifacts and disk image."
