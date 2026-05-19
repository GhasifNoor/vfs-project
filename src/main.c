/*
 * main.c  —  Entry Point
 *
 * Simple Virtual File System (VFS)
 * OS Lab Final Project — SZABIST Gharo
 */

#include <stdio.h>
#include "fs.h"

/* shell_run is defined in shell.c */
void shell_run(void);

int main(void)
{
    shell_run();
    return 0;
}
