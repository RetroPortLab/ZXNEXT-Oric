// NEXTOric: the Microdisc's disk images, as MiSTer's ARM side serves them to
// the Oric core (hps_io's block interface: Main_MiSTer's user_io.cpp).
//
// The core asks for a 512-byte block of a drive's image (sd_rd, or sd_wr
// for a write) at a block number (sd_lba); the answer is the "ack", during
// which the block's bytes go into, or come out of, the core's buffer.  The
// images are MiSTer's: EDSK (.dsk), read through the WD1793's own tables.
//
// GPL-3.0
#include "lib.h"
#include "hw.h"
#include "fatfs/ff.h"
#include "disks.h"

static FIL f[D_SLOTS];
static uint8_t open_[D_SLOTS], ro_[D_SLOTS];
static uint8_t blk[512];

int disk_mounted(int slot)  { return open_[slot]; }
int disk_readonly(int slot) { return ro_[slot]; }

void disk_unmount(int slot)
{
	if (open_[slot]) f_close(&f[slot]);
	open_[slot] = 0;
	IMG_SIZE = 0;
	IMG_MOUNT = (uint32_t)slot;
}

int disk_mount(int slot, const char *path, const char **why)
{
	if (open_[slot]) { f_close(&f[slot]); open_[slot] = 0; }
	int ro = 0;
	if (f_open(&f[slot], path, FA_READ | FA_WRITE) != FR_OK) {
		if (f_open(&f[slot], path, FA_READ) != FR_OK) { *why = "Can't open the file"; return 0; }
		ro = 1;
	}
	uint32_t size = f_size(&f[slot]);
	if (size < 256 || size > 0x100000) { f_close(&f[slot]); *why = size < 256 ? "Too small for a disk" : "Over 1 MB: not a disk"; return 0; }
	char sig[8]; UINT n;
	if (f_read(&f[slot], sig, 8, &n) != FR_OK || n < 8 || memcmp(sig, "EXTENDED", 8)) {
		f_close(&f[slot]); *why = "Not an EDSK .dsk image"; return 0;
	}
	f_lseek(&f[slot], 0);
	open_[slot] = 1;
	ro_[slot] = ro;
	IMG_SIZE = size;
	IMG_MOUNT = (uint32_t)slot | (ro ? 0x100u : 0);
	printf_("disk %d: %s, %u KB%s\n", slot, path, (unsigned)(size >> 10), ro ? " (read only)" : "");
	return 1;
}

static void serve_read(int slot)
{
	BLK_SEL = (uint32_t)slot;
	uint32_t lba = BLK_LBA;
	UINT n = 0;
	if (!open_[slot] || f_lseek(&f[slot], (FSIZE_t)lba * 512u) != FR_OK || f_read(&f[slot], blk, 512, &n) != FR_OK) n = 0;
	if (n < 512) memset(blk + n, 0, 512 - n);
	BLK_SEL = (uint32_t)slot | 0x100u;
	for (int i = 0; i < 512; i++) BLK_DATA = blk[i];
	BLK_SEL = (uint32_t)slot;
}

static void serve_write(int slot)
{
	BLK_SEL = (uint32_t)slot;
	uint32_t lba = BLK_LBA;
	BLK_SEL = (uint32_t)slot | 0x100u;
	for (int i = 0; i < 512; i++) blk[i] = (uint8_t)BLK_DATA;
	BLK_SEL = (uint32_t)slot;
	UINT n;
	if (open_[slot] && !ro_[slot] && f_lseek(&f[slot], (FSIZE_t)lba * 512u) == FR_OK) {
		f_write(&f[slot], blk, 512, &n);
		f_sync(&f[slot]);
	}
}

void disk_poll(void)
{
	uint32_t r = BLK_REQ;
	if (!r) return;
	for (int s = 0; s < D_SLOTS; s++) {
		if (r & (1u << s)) serve_read(s);
		else if (r & (0x100u << s)) serve_write(s);
	}
}
