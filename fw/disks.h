// NEXTOric: the Microdisc's disk images (disks.c)
#ifndef DISKS_H
#define DISKS_H

#include <stdint.h>

enum { D_A = 0, D_B = 1, D_SLOTS = 2 };   // (the core has drives A and B: next/oricnext_core.v)

int  disk_mount(int slot, const char *path, const char **why);   // 1 = mounted
void disk_unmount(int slot);
int  disk_mounted(int slot);
int  disk_readonly(int slot);
void disk_poll(void);             // often: serve the core's block requests

#endif
