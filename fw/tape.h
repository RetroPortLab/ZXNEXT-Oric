// NEXTOric: what the Oric saves to tape (tape.c)
#ifndef TAPE_H
#define TAPE_H

#include <stdint.h>
#include "fatfs/ff.h"

#define TAPE_MAX 163840u           // the core's tape: 160 KB

enum { TS_NONE, TS_ADDED, TS_NEW, TS_CUT, TS_FAIL };   // what became of a save

FRESULT  tape_create(FIL *f, char *path, int n, const char *dir, const char *name);
uint32_t tape_waiting(uint32_t count);
int      tape_save(uint32_t count, const char *tape, char *file, int n);

// (main.c)
uint16_t sram_at(uint32_t waddr);

#endif
